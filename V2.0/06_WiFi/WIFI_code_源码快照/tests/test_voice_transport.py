"""Run the production HTTP exchange against a deterministic, fragmented HTTP client."""
from pathlib import Path
import tempfile
import subprocess

root=Path(__file__).resolve().parents[1]
src=(root/'main/whale_voice.cc').read_text(encoding='utf-8')
start=src.index('static const char* TAG')
end=src.index('static std::string uuid()')
fake=r"""
#include "voice_ports.h"
#include "wav_stream.h"
#include <cassert>
#include <cerrno>
#include <cstdlib>
#include <inttypes.h>
#include <string>
#include <strings.h>
#include <vector>
#include <cstdio>
#include <winsock2.h>
#define select fake_select
static int fake_select(int,fd_set*,fd_set*,void*,timeval*){return 1;}
struct ReplyPlayer { bool enqueue(const uint8_t*,size_t,size_t){return true;} };
struct cJSON{};
static cJSON* cJSON_ParseWithLength(const char*,size_t){return nullptr;}
using esp_err_t=int;
constexpr int ESP_OK=0,ESP_FAIL=-1,ESP_ERR_NOT_FOUND=0x105,ESP_ERR_HTTP_EAGAIN=0x7007;
constexpr int HTTP_EVENT_ON_CONNECTED=1,HTTP_EVENT_ON_HEADER=2,HTTP_EVENT_ON_DATA=3;
constexpr int HTTP_METHOD_GET=0,HTTP_METHOD_POST=1,MALLOC_CAP_8BIT=1;
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
#define CLOUD_API_BASE "https://unit.invalid"
#define CLOUD_DEVICE_TOKEN "fixture"
static int64_t esp_timer_get_time(){static int64_t now=0;return ++now;}
static void vTaskDelay(int){}
static void esp_crt_bundle_attach(){}
static void*heap_caps_malloc(size_t n,int){return malloc(n);}
static void*heap_caps_realloc(void*p,size_t n,int){return realloc(p,n);}
struct Http;
struct esp_http_client_event_t{int event_id;void*user_data;const char*header_key;const char*header_value;void*data;int data_len;Http*client;};
struct esp_http_client_config_t{const char* url;int timeout_ms,buffer_size;void(*crt_bundle_attach)();bool disable_auto_redirect,keep_alive_enable,is_async;void*user_data;int(*event_handler)(esp_http_client_event_t*);};
struct Http{esp_http_client_config_t cfg;void*user;int method=0;size_t at=0;};
using esp_http_client_handle_t=Http*;
static int connections=0,opened=0,writes=0,reads=0;
static bool keepalive=true, truncated=false,cancelled=false;
static std::vector<char> wire;
static const std::string reply="{\"ok\":true}";
static Http*esp_http_client_init(const esp_http_client_config_t*c){++connections;return new Http{*c,c->user_data};}
static int esp_http_client_get_socket(Http*){return 1;}
static int esp_http_client_set_user_data(Http*h,void*p){h->user=p;return 0;}
static int esp_http_client_cleanup(Http*h){delete h;return 0;}
static int esp_http_client_set_url(Http*h,const char*){h->at=0;return 0;}
static int esp_http_client_set_header(Http*,const char*,const char*){return 0;}
static int esp_http_client_set_post_field(Http*,const char*,int){return 0;}
static int esp_http_client_set_method(Http*h,int method){h->method=method;return 0;}
static int esp_http_client_get_status_code(Http*){return 200;}
static bool esp_http_client_is_persistent_connection(Http*){return keepalive;}
static int esp_http_client_open(Http*,int){++opened;wire.clear();return 0;}
static int esp_http_client_write(Http*,const char*p,int n){
 if(++writes%4==1){errno=EAGAIN;return -1;}
 n=std::min(713,n);wire.insert(wire.end(),p,p+n);return n;
}
static int64_t esp_http_client_fetch_headers(Http*h){
 esp_http_client_event_t e{HTTP_EVENT_ON_HEADER,h->user,"Content-Type","application/json",nullptr,0,h};
 h->cfg.event_handler(&e);return reply.size();
}
static bool esp_http_client_is_complete_data_received(Http*h){return h->at==reply.size();}
static int esp_http_client_read(Http*h,char* buf,int n){
 if(truncated && h->at) return 0;
 if(h->at==reply.size()) return 0;
 if(++reads%3==1){errno=EAGAIN;return -ESP_ERR_HTTP_EAGAIN;}
 size_t count=std::min<size_t>(std::min(n,5),reply.size()-h->at);
 memcpy(buf,reply.data()+h->at,count);h->at+=count;return int(count);
}
"""
test=r"""
struct Clip: PcmSource{
 std::vector<int16_t> pcm;
 size_t size()const override{return pcm.size();}
 bool read(size_t at,int16_t*out,size_t n)const override{memcpy(out,pcm.data()+at,n*2);return true;}
};
int main(){
 io.cancelled=[](){return cancelled;};
 Clip clip;for(int i=0;i<23211;++i)clip.pcm.push_back(int16_t(i*5));
 Response out;
 assert(request("/asr","audio/pcm",&clip,clip.size()*2,out,"same-id"));
 assert(wire.size()==clip.size()*2&&!memcmp(wire.data(),clip.pcm.data(),wire.size()));
 assert(out.size==reply.size()&&!memcmp(out.data,reply.data(),out.size));
 assert(request("/chat","application/json","{}",2,out));
 assert(connections==1 && opened==2 && std::string(wire.begin(),wire.end())=="{}");
 keepalive=false;assert(request("/status",nullptr,nullptr,0,out));assert(!http);
 truncated=true;assert(!request("/status",nullptr,nullptr,0,out));assert(!http && connections==2);
 cancelled=true;assert(!request("/status",nullptr,nullptr,0,out));assert(connections==2);
 puts("PASS: PCM partial writes/EAGAIN, response fragments, ASR-to-chat reuse, close, truncation and cancel");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    file=Path(tmp)/'transport.cpp'
    file.write_text(fake+src[start:end]+test,encoding='utf-8')
    exe=Path(tmp)/'transport.exe'
    subprocess.run(['g++','-std=c++17','-I'+str(root/'main'),str(file),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
