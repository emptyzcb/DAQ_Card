/* IronLink DAQ V2 / ESP32-C3-WROOM-02-H4. USB Serial/JTAG owns the console. */
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "wifi_network.h"
#include "wifi_store.h"
#include "wifi_session.h"

#define PORT 5000
#define MAX_PEERS 4
#define UART_LINK UART_NUM_1
#define TAG "IronLink"
#ifdef CONFIG_ESP_CONSOLE_UART_DEFAULT
#error "Switch console to USB Serial/JTAG before using GPIO20/21"
#endif

static Peer peers[MAX_PEERS];
static IlRoute routes[MAX_PEERS];
static uint32_t link_seq;
static int64_t now_ms(void) {return esp_timer_get_time()/1000;}
static int online(uint32_t index) {return index<MAX_PEERS && il_network_alive(routes[index]);}
static void start_uart(void)
{
    const uart_config_t cfg={
        .baud_rate=115200, .data_bits=UART_DATA_8_BITS, .parity=UART_PARITY_DISABLE,
        .stop_bits=UART_STOP_BITS_1, .flow_ctrl=UART_HW_FLOWCTRL_DISABLE,
        .source_clk=UART_SCLK_DEFAULT
    };
    ESP_ERROR_CHECK(uart_driver_install(UART_LINK,2048,0,0,NULL,0));
    ESP_ERROR_CHECK(uart_param_config(UART_LINK,&cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_LINK,21,20,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE));
}

/* One outstanding UART transaction across all network clients. Never retry writes. */
static unsigned transfer(const uint8_t *req, unsigned len, uint8_t *reply, uint32_t slot)
{
    static uint8_t wire[IL_WIRE_MAX];
    IlParser parser={0};
    uint8_t chunk[128];
    uint32_t seq=++link_seq;
    unsigned size=il_pack(IL_REQUEST,seq,req,len,wire);
    if(!size || !online(slot) || uart_write_bytes(UART_LINK,wire,size)!=(int)size) return 0;
    /* Flash programming is synchronous on the MCU. Keep the read timeout
     * short for sampling and allow the existing save operations to finish. */
    unsigned wait_ms=400U;
    if(req[7]==0x41 && (req[8]==5 || req[8]==8)) wait_ms=6000U;
    if(req[7]==0x42 && req[8]==2) wait_ms=18000U;
    if(req[7]==0x43) wait_ms=13000U;
    int64_t deadline=now_ms()+wait_ms;
    while(now_ms()<deadline && online(slot)) {
        int count=uart_read_bytes(UART_LINK,chunk,sizeof chunk,pdMS_TO_TICKS(20));
        if(count<0) break;
        for(int i=0;i<count;i++) {
            uint32_t id=0;
            unsigned n=il_feed(&parser,chunk[i],IL_REPLY,&id);
            const uint8_t *adu=parser.buf+5;
            if(n && id==seq && adu[6]==req[6] && il_get16(adu)==il_get16(req) &&
               (adu[7]==req[7] || adu[7]==(req[7]|0x80))) {
                memcpy(reply,adu,n);
                return n;
            }
        }
    }
    ESP_LOGW(TAG,"STM32 timeout TID=%04x; no retry",il_get16(req));
    return 0;
}

static const SessionOps ops={now_ms,esp_fill_random,il_hmac256,transfer,il_network_setup};

static void drop(Peer *p)
{
    if(p->fd>=0) close(p->fd);
    *p=(Peer){.fd=-1};
}
static void accept_peer(int listener)
{
    int fd=accept(listener,NULL,NULL);
    if(fd<0) return;
    struct sockaddr_in local;
    socklen_t length=sizeof local;
    if (getsockname(fd,(struct sockaddr*)&local,&length)<0) {close(fd);return;}
    IlRoute route=il_network_accept(ntohl(local.sin_addr.s_addr));
    if (!route.ip) {close(fd);return;}
    struct timeval t={0,200000};
    if(setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof t)==0) {
        for(unsigned i=0;i<MAX_PEERS;i++) {
            if(peers[i].fd<0 && fd<FD_SETSIZE) {
                routes[i]=route;
                peers[i]=(Peer){.fd=fd,.idle_limit=now_ms()+120000};
                return;
            }
        }
    }
    close(fd);
}
static int receive_peer(Peer *p, uint32_t slot)
{
    /* Read at most the missing bytes; pipelined ADUs stay in the socket. */
    unsigned want=p->used<6 ? 6U : 6U+il_get16(p->rx+4);
    int nr=recv(p->fd,p->rx+p->used,want-p->used,MSG_DONTWAIT);
    if(nr<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR)) return 1;
    if(nr<=0) return 0;
    if(!p->used) p->frame_limit=now_ms()+2000;
    p->used+=nr;
    if(p->used<6) return 1;
    if(!il_header(p->rx)) return 0;
    if(p->used<6U+il_get16(p->rx+4)) return 1;
    uint8_t response[IL_MAX];
    unsigned length=il_request(&ops,p,response,slot);
    if(!length) return 0;
    if(!online(slot)) return 0;
    for(unsigned off=0;off<length;) {
        int sent=send(p->fd,response+off,length-off,0);
        if(sent<=0) return 0;
        off+=sent;
    }
    p->used=0;
    p->idle_limit=now_ms()+120000;
    return 1;
}
static int open_discovery(void)
{
    int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if (fd<0) return -1;
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(IL_DISCOVERY_PORT),
                             .sin_addr.s_addr=htonl(INADDR_ANY)};
    if (fd>=FD_SETSIZE || bind(fd,(struct sockaddr*)&addr,sizeof addr)<0 ||
        fcntl(fd,F_SETFL,O_NONBLOCK)<0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void discover(int fd)
{
    struct sockaddr_in source;
    socklen_t len=sizeof source;
    uint8_t query[17],response[16];
    int n=recvfrom(fd,query,sizeof query,MSG_DONTWAIT,(struct sockaddr*)&source,&len);
    if (n<=0) return;
    unsigned count=il_network_discovery(query,(unsigned)n,response);
    if (count) sendto(fd,response,count,0,(struct sockaddr*)&source,len);
}

static void serve(void)
{
    int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(fd<0) return;
    int one=1;
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(PORT),.sin_addr.s_addr=htonl(INADDR_ANY)};
    if(fd>=FD_SETSIZE || bind(fd,(struct sockaddr*)&addr,sizeof addr)<0 ||
       listen(fd,MAX_PEERS)<0 || fcntl(fd,F_SETFL,O_NONBLOCK)<0) {
        ESP_LOGE(TAG,"listen failed: %d",errno);
        close(fd);
        return;
    }
    for(unsigned i=0;i<MAX_PEERS;i++) peers[i].fd=-1;
    int udp=open_discovery();
    int64_t retry_udp=now_ms()+5000;
    for (;;) {
        il_network_poll();
        if (udp<0 && now_ms()>=retry_udp) {
            udp=open_discovery();
            retry_udp=now_ms()+5000;
        }
        fd_set readable;
        FD_ZERO(&readable); FD_SET(fd,&readable);
        int high=fd;
        if (udp>=0) {FD_SET(udp,&readable);if(udp>high) high=udp;}
        for(unsigned i=0;i<MAX_PEERS;i++) {
            Peer *p=peers+i;
            if(p->fd<0) continue;
            if(!online(i) || now_ms()>(p->used?p->frame_limit:p->idle_limit)) {drop(p);continue;}
            FD_SET(p->fd,&readable);
            if(p->fd>high) high=p->fd;
        }
        struct timeval wait={0,100000};
        int count=select(high+1,&readable,NULL,NULL,&wait);
        if(count<0 && errno==EINTR) continue;
        if(count<0) break;
        if(!count) continue;
        if(udp>=0 && FD_ISSET(udp,&readable)) discover(udp);
        for(unsigned i=0;i<MAX_PEERS;i++) {
            Peer *p=peers+i;
            if(p->fd>=0 && FD_ISSET(p->fd,&readable) && (!online(i) || !receive_peer(p,i))) drop(p);
        }
        if(FD_ISSET(fd,&readable)) accept_peer(fd);
    }
    if(udp>=0) close(udp);
    for(unsigned i=0;i<MAX_PEERS;i++) drop(peers+i);
    close(fd);
}
void app_main(void)
{
    start_uart();
    il_network_start();
    link_seq=esp_random();
    for(;;) {
        il_network_poll();
        serve();
        vTaskDelay(pdMS_TO_TICKS(300));
    }
}
