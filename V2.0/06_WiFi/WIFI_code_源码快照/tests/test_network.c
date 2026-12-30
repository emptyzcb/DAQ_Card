/* Deterministic integration tests. Replace only ESP-IDF and device storage,
 * and execute the same network task and event handlers as the device. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "../main/wifi_store.h"
#include "../main/wifi_network.h"

#define IRONLINK_WIFI_IDF_H
#define FIXED_WIFI_SSID ""
#define FIXED_WIFI_PASSWORD ""
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED 2
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED 3
#define ESP_ERROR_CHECK(e) assert((e)==ESP_OK)
static void trace(int first,...){(void)first;}
#define ESP_LOGI(tag,fmt,...) trace(0,__VA_ARGS__)
#define ESP_LOGE(tag,fmt,...) ((void)0)
#define ESP_LOGW(tag,fmt,...) ((void)0)
#define IP2STR(p) (p)
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(lock) ((void)(lock))
#define portEXIT_CRITICAL(lock) ((void)(lock))
#define ntohl(v) (v)
#define htonl(v) (v)
#define WIFI_INIT_CONFIG_DEFAULT() ((wifi_init_config_t){1})
enum { WIFI_EVENT=1,IP_EVENT,WIFI_EVENT_STA_CONNECTED,WIFI_EVENT_STA_DISCONNECTED,
       IP_EVENT_STA_LOST_IP,IP_EVENT_STA_GOT_IP,ESP_EVENT_ANY_ID,ESP_MAC_WIFI_STA,
       WIFI_STORAGE_RAM,WIFI_IF_STA,WIFI_IF_AP,WIFI_AUTH_WPA2_PSK,WIFI_MODE_APSTA,
       WIFI_PS_NONE,WPA3_SAE_PWE_BOTH };
typedef int esp_err_t,portMUX_TYPE,esp_event_base_t,esp_netif_t;
typedef struct {uint32_t addr;} esp_ip4_addr_t;
typedef struct {esp_ip4_addr_t ip,netmask,gw;} esp_netif_ip_info_t;
typedef struct {esp_netif_ip_info_t ip_info;} ip_event_got_ip_t;
typedef struct {uint8_t reason;} wifi_event_sta_disconnected_t;
typedef struct {uint8_t ssid[33];} wifi_ap_record_t;
typedef struct {int nvs_enable;} wifi_init_config_t;
typedef struct {
    struct {uint8_t ssid[32],password[64]; struct {int authmode;} threshold;
            struct {int capable;} pmf_cfg; int sae_pwe_h2e;} sta;
    struct {uint8_t ssid[32],password[64],ssid_len;int max_connection,authmode,channel;} ap;
} wifi_config_t;

static int64_t clock_ms;
static int connects,saves,reauth,ap_config,allow_save=1,ap_ready;
static esp_netif_t interfaces[2];
static esp_netif_ip_info_t ap_info={.ip.addr=0xc0a80401u};
static wifi_ap_record_t associated;
static IlProfile flash;
static int64_t esp_timer_get_time(void){return 1000*clock_ms;}
static int esp_netif_init(void){return 0;}
static int nvs_flash_init(void){return 0;}
static int esp_event_loop_create_default(void){return 0;}
static esp_netif_t *esp_netif_create_default_wifi_sta(void){return interfaces;}
static esp_netif_t *esp_netif_create_default_wifi_ap(void){return interfaces+1;}
static int esp_read_mac(uint8_t *out,int id){(void)id;memcpy(out,"ABC123",6);return 0;}
static int esp_netif_set_hostname(esp_netif_t *n,const char *s){(void)n;assert(!strcmp(s,"IronLink-313233"));return 0;}
static int esp_wifi_init(wifi_init_config_t *init){assert(!init->nvs_enable);return 0;}
static int esp_event_handler_register(int b,int i,void(*cb)(void*,int,int32_t,void*),void *p)
    {(void)b;(void)i;(void)cb;(void)p;return 0;}
static int esp_wifi_set_storage(int m){assert(m==WIFI_STORAGE_RAM);return 0;}
static int esp_wifi_set_mode(int m){assert(m==WIFI_MODE_APSTA);return 0;}
static int esp_wifi_set_config(int iface,wifi_config_t *cfg){
    if (iface==WIFI_IF_AP) {
        assert(cfg->ap.authmode==WIFI_AUTH_WPA2_PSK && cfg->ap.max_connection==4);
        assert(!strcmp((char*)cfg->ap.ssid,"IronLink-313233") && strlen((char*)cfg->ap.password)==20);
        ++ap_config;
    } else memcpy(associated.ssid,cfg->sta.ssid,32);
    return 0;
}
static int esp_wifi_start(void){return 0;}
static int esp_wifi_set_ps(int p){(void)p;return 0;}
static int esp_netif_get_ip_info(esp_netif_t *n,esp_netif_ip_info_t *ip){(void)n;*ip=ap_ready?ap_info:(esp_netif_ip_info_t){0};return 0;}
static int esp_netif_set_ip_info(esp_netif_t *n,esp_netif_ip_info_t *ip){(void)n;ap_info=*ip;return 0;}
static int esp_netif_dhcps_start(esp_netif_t *n){(void)n;return 0;}
static int esp_netif_dhcps_stop(esp_netif_t *n){(void)n;return 0;}
static int esp_wifi_deauth_sta(int id){(void)id;reauth++;return 0;}
static int esp_wifi_sta_get_ap_info(wifi_ap_record_t *r){*r=associated;return 0;}
static int esp_wifi_connect(void){connects++;return 0;}
static int esp_wifi_disconnect(void){return 0;}
static void mbedtls_platform_zeroize(void *p,size_t n){memset(p,0,n);}
int il_hmac256(const uint8_t *p,unsigned n,uint8_t *out){(void)p;(void)n;memset(out,1,32);return 1;}
int il_store_init(const uint8_t id[3],IlProfile *p){(void)id;if(flash.ssid_len)*p=flash;return 1;}
int il_store_available(void){return 1;}
int il_store_save(const IlProfile *p){if(!allow_save)return 0;flash=*p;++saves;return 1;}
int il_open_setup(const IlRecord *r,IlProfile *p){(void)r;(void)p;return 0;}

#include "../main/wifi_network.c"

static void poll_at(int t) {clock_ms=t;il_network_poll();}
static void connected(uint32_t ip) {
    on_event(NULL,WIFI_EVENT,WIFI_EVENT_STA_CONNECTED,NULL);
    ip_event_got_ip_t lease={.ip_info={.ip.addr=ip,.netmask.addr=0xffffff00}};
    on_event(NULL,IP_EVENT,IP_EVENT_STA_GOT_IP,&lease);
}
static void disconnected(void) {
    wifi_event_sta_disconnected_t e={.reason=201};
    on_event(NULL,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&e);
}

int main(void)
{
    const IlProfile good={4,8,"good","password"},bad={3,9,"bad","password2"};
    const uint32_t lan_ip=0xc0a80138u;
    il_network_start();
    /* Simulate AP readiness arriving after esp_wifi_start returns. */
    ap_ready=1;
    poll_at(1000);
    IlRoute local=il_network_accept(0xc0a80401);
    assert(il_network_alive(local) && connects==0 && ap_config==1);
    assert(il_schedule(&gateway.setup,&good,1,1000)==IL_ACCEPT);
    poll_at(1500);poll_at(2000);
    assert(connects==1 && !saves);
    connected(lan_ip);poll_at(2200);
    assert(gateway.router_ip==lan_ip && !saves);
    poll_at(5300);
    assert(gateway.setup.phase==IL_SAVED && saves==1);
    IlRoute lan=il_network_accept(lan_ip);
    assert(il_network_alive(lan));
    disconnected();
    assert(!il_network_alive(lan) && il_network_alive(local));
    poll_at(5500);poll_at(6400);assert(connects==1);
    poll_at(6500);assert(connects==2);
    connected(lan_ip);poll_at(6700);
    assert(!il_network_alive(lan) && il_network_alive(local));
    assert(il_schedule(&gateway.setup,&bad,2,6800)==IL_ACCEPT);
    poll_at(7300);
    disconnected();poll_at(7400);poll_at(7900);
    assert(connects==3);
    disconnected();poll_at(8000);poll_at(9000);
    poll_at(37300);poll_at(37800);
    assert(gateway.setup.phase==IL_ROLLBACK && !memcmp(associated.ssid,"good",4));
    assert(il_network_alive(local) && saves==1 && ap_config==1);
    connected(0xc0a8041cu);poll_at(38000);
    assert(reauth==1 && ap_info.ip.addr==0xc0a84d01u && !il_network_alive(local));
    local=il_network_accept(0xc0a84d01u);
    assert(il_network_alive(local));
    /* A password-only change on the same network still needs a new lease. */
    IlProfile updated=good; updated.password[0]='B';
    assert(il_schedule(&gateway.setup,&updated,3,38000)==IL_ACCEPT);
    poll_at(38500);poll_at(42100);
    assert(saves==1);
    disconnected();poll_at(42400);poll_at(43500);
    connected(0xc0a8041cu);poll_at(44000);
    allow_save=0;
    poll_at(47100);
    assert(gateway.setup.phase==IL_STORAGE_ERROR && saves==1);
    assert(!memcmp(&gateway.setup.active,&good,sizeof good) && il_network_alive(local));
    puts("PASS AP-only boot, router join, retry, lease loss, recovery, overlapping subnets, password-only change, failed commit");
}
