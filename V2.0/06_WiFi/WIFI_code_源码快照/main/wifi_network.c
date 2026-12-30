/* Only the gateway task owns profiles, retries and persistence.
 * ESP-IDF events publish a small snapshot. No socket or NVS work on that thread. */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "wifi_idf.h"
#include "wifi_network.h"
#include "wifi_store.h"

_Static_assert(sizeof(FIXED_WIFI_SSID)<=33,"Check default SSID");
_Static_assert(sizeof(FIXED_WIFI_SSID)==1 ||
    (sizeof(FIXED_WIFI_PASSWORD)>=9 && sizeof(FIXED_WIFI_PASSWORD)<=64),"Check default password");

#define TAG "IronLink.WiFi"
typedef struct {
    uint32_t epoch,ip,mask;
    uint8_t associated,reason;
} Station;
static portMUX_TYPE state_lock=portMUX_INITIALIZER_UNLOCKED;
static Station state={.epoch=1};
static IlGateway gateway;
static esp_netif_t *ap;
static IlRetry retry;
static uint32_t last_epoch,attempt_epoch;
static int configured,paired;
static int64_t next_poll,dhcp_retry;
static int64_t now_ms(void) {return esp_timer_get_time()/1000;}

static Station snapshot(void)
{
    portENTER_CRITICAL(&state_lock);
    Station copy=state;
    portEXIT_CRITICAL(&state_lock);
    return copy;
}
static void on_event(void *ctx,esp_event_base_t base,int32_t id,void *data)
{
    (void)ctx;
    portENTER_CRITICAL(&state_lock);
    if (base==WIFI_EVENT && id==WIFI_EVENT_STA_CONNECTED) {
        state.associated=1;
    } else if (base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) {
        state.associated=0;
        state.reason=((wifi_event_sta_disconnected_t*)data)->reason;
        state.ip=0;
        ++state.epoch;
    } else if (base==IP_EVENT && id==IP_EVENT_STA_LOST_IP) {
        state.ip=0;
        ++state.epoch;
    } else if (base==IP_EVENT && id==IP_EVENT_STA_GOT_IP && state.associated) {
        const ip_event_got_ip_t *ev=data;
        state.ip=ntohl(ev->ip_info.ip.addr);
        state.mask=ntohl(ev->ip_info.netmask.addr);
        state.reason=0;
        ++state.epoch;
    }
    if (!state.epoch) state.epoch=1;
    portEXIT_CRITICAL(&state_lock);
}

static IlLink current_link(void)
{
    Station s=snapshot();
    return (IlLink){gateway.ap_ip,paired && s.ip==gateway.router_ip?s.ip:0,s.epoch};
}
IlRoute il_network_accept(uint32_t local_ip)
{
    IlLink l=current_link();
    return il_route_open(&l,local_ip);
}
int il_network_alive(IlRoute route)
{
    IlLink l=current_link();
    return il_route_up(&l,route);
}

static void avoid_overlap(const Station *s)
{
    uint32_t prefix=s->mask&0xffffff00u;
    if (!prefix || ((gateway.ap_ip^s->ip)&prefix)) return;
    uint32_t alternate=il_ap_address(s->ip,s->mask);
    if (alternate==gateway.ap_ip) return;
    esp_netif_ip_info_t info={.ip.addr=htonl(alternate),.netmask.addr=htonl(0xffffff00u),
                              .gw.addr=htonl(alternate)};
    esp_err_t stop=esp_netif_dhcps_stop(ap);
    if (stop!=ESP_OK && stop!=ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
        ESP_LOGW(TAG,"AP DHCP stop: %s",esp_err_to_name(stop));
        return;
    }
    esp_err_t change=esp_netif_set_ip_info(ap,&info);
    esp_err_t restart=esp_netif_dhcps_start(ap);
    if (restart!=ESP_OK && restart!=ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED) {
        dhcp_retry=now_ms()+2000;
        ESP_LOGE(TAG,"AP DHCP start: %s",esp_err_to_name(restart));
    }
    if (change==ESP_OK) {
        gateway.ap_ip=alternate;
        ESP_LOGI(TAG,"AP moved to " IPSTR,IP2STR(&info.ip));
        esp_wifi_deauth_sta(0); /* renew the clients' old leases */
    } else ESP_LOGW(TAG,"AP address: %s",esp_err_to_name(change));
}

static const IlProfile *target(void)
{
    return (gateway.setup.phase==IL_JOINING || gateway.setup.phase==IL_CHECKING)
        ? &gateway.setup.pending : &gateway.setup.active;
}
static int matches_target(const IlProfile *p)
{
    wifi_ap_record_t record;
    return esp_wifi_sta_get_ap_info(&record)==ESP_OK &&
        strnlen((const char*)record.ssid,sizeof record.ssid)==p->ssid_len &&
        !memcmp(record.ssid,p->ssid,p->ssid_len);
}
static void switch_profile(int64_t now)
{
    configured=paired=0;
    gateway.router_ip=0;
    esp_wifi_disconnect();
    il_retry_reset(&retry,now+450);
}
static void join(const IlProfile *p,int64_t now)
{
    wifi_config_t cfg={0};
    memcpy(cfg.sta.ssid,p->ssid,p->ssid_len);
    memcpy(cfg.sta.password,p->password,p->pass_len);
    cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    cfg.sta.pmf_cfg.capable=true;
    cfg.sta.sae_pwe_h2e=WPA3_SAE_PWE_BOTH;
    esp_err_t rc=esp_wifi_set_config(WIFI_IF_STA,&cfg);
    mbedtls_platform_zeroize(&cfg,sizeof cfg);
    attempt_epoch=snapshot().epoch;
    if (rc==ESP_OK) rc=esp_wifi_connect();
    configured=rc==ESP_OK;
    if (configured) il_retry_started(&retry,now);
    else {
        ESP_LOGW(TAG,"Station connect: %s",esp_err_to_name(rc));
        il_retry_failed(&retry,now);
    }
}

void il_network_poll(void)
{
    int64_t now=now_ms();
    if (now<next_poll) return;
    next_poll=now+100;
    Station s=snapshot();
    if (!gateway.ap_ip) {
        /* On some boots the AP interface becomes ready asynchronously. */
        esp_netif_ip_info_t info;
        if (esp_netif_get_ip_info(ap,&info)==ESP_OK && info.ip.addr) {
            gateway.ap_ip=ntohl(info.ip.addr);
            ESP_LOGI(TAG,"AP ready at " IPSTR,IP2STR(&info.ip));
            if (paired) avoid_overlap(&s);
        }
    }
    if (dhcp_retry && now>=dhcp_retry) {
        esp_err_t rc=esp_netif_dhcps_start(ap);
        dhcp_retry=(rc==ESP_OK || rc==ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED) ? 0 : now+2000;
    }
    if (s.epoch!=last_epoch) {
        last_epoch=s.epoch;
        int was_online=paired;
        paired=configured && s.epoch!=attempt_epoch && s.ip && s.associated && matches_target(target());
        gateway.router_ip=paired?s.ip:0;
        if (paired) {
            if (gateway.ap_ip) avoid_overlap(&s);
            il_retry_reset(&retry,now);
            esp_ip4_addr_t ip={.addr=htonl(s.ip)};
            ESP_LOGI(TAG,"Router address " IPSTR,IP2STR(&ip));
        } else if (configured && (retry.started || was_online)) {
            if (!s.associated) {
                configured=0;
                il_retry_failed(&retry,now);
            } else if (was_online) {
                il_retry_started(&retry,now); /* allow DHCP to recover */
            }
        }
        if (gateway.setup.phase!=IL_ROLLBACK && gateway.setup.phase!=IL_STORAGE_ERROR)
            gateway.reason=s.reason;
    }

    int action=il_tick(&gateway.setup,now,paired,s.epoch,il_store_save);
    if (action!=IL_KEEP) {
        if (gateway.setup.phase==IL_STORAGE_ERROR) gateway.can_store=il_store_available();
        if (action==IL_CONNECT_NEW) gateway.reason=0;
        switch_profile(now);
        return;
    }
    const IlProfile *p=target();
    if (!p->ssid_len) return; /* first boot without a router profile */
    int due=il_retry_due(&retry,now,s.associated,paired);
    if (due==IL_RESTART) {
        esp_wifi_disconnect();
        configured=0;
        il_retry_failed(&retry,now);
    } else if (due==IL_TRY) join(p,now);
}

void il_network_start(void)
{
    esp_err_t nvs=nvs_flash_init(); /* shared partition: never erase it on failure */
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *sta=esp_netif_create_default_wifi_sta();
    ap=esp_netif_create_default_wifi_ap();
    ESP_ERROR_CHECK(sta && ap ? ESP_OK : ESP_FAIL);
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac,ESP_MAC_WIFI_STA));
    memcpy(gateway.id,mac+3,3);
    char name[24];
    snprintf(name,sizeof name,"IronLink-%02X%02X%02X",mac[3],mac[4],mac[5]);
    ESP_ERROR_CHECK(esp_netif_set_hostname(sta,name));

    IlProfile *defaults=&gateway.setup.active;
    defaults->ssid_len=sizeof(FIXED_WIFI_SSID)-1;
    defaults->pass_len=sizeof(FIXED_WIFI_PASSWORD)-1;
    if (defaults->ssid_len) {
        memcpy(defaults->ssid,FIXED_WIFI_SSID,defaults->ssid_len);
        memcpy(defaults->password,FIXED_WIFI_PASSWORD,defaults->pass_len);
    }
    gateway.can_store=nvs==ESP_OK && il_store_init(gateway.id,defaults);
    if (!gateway.can_store) ESP_LOGW(TAG,"Storage unavailable; setup disabled");
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable=0; /* the WiFi driver must not save unverified credentials */
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,on_event,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,on_event,NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_LOST_IP,on_event,NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    wifi_config_t cfg={0};
    cfg.ap.ssid_len=strlen(name);
    memcpy(cfg.ap.ssid,name,cfg.ap.ssid_len);
    cfg.ap.max_connection=4;
    cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;
    cfg.ap.channel=1;
    ESP_ERROR_CHECK(il_ap_password(gateway.id,il_hmac256,(char*)cfg.ap.password)?ESP_OK:ESP_FAIL);
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,&cfg));
    mbedtls_platform_zeroize(&cfg,sizeof cfg);
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_LOGI(TAG,"%s TCP 5000",name);
    il_retry_reset(&retry,now_ms()+400);
}

unsigned il_network_setup(const uint8_t *q,unsigned n,uint8_t *out)
{
    return il_gateway_request(&gateway,q,n,out,now_ms(),il_open_setup);
}
unsigned il_network_discovery(const uint8_t *q,unsigned n,uint8_t *out)
{
    return il_discover(&gateway,q,n,out);
}
