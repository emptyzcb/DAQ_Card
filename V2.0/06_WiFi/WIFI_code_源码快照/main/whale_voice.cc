#include "whale_voice.h"
#include "reply_player.h"
#include "lwip/sockets.h"
#include "voice_audio.h"
#include "wav_stream.h"
#include "cloud_device_config.local.h"
#include <algorithm>

#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "nvs.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string>
#include <cstring>
#include <strings.h>
#include <ctime>
#include <cstdlib>
#include <cstdio>
#include <memory>
#include <new>
#include <inttypes.h>
#include <cerrno>
#if !CONFIG_MBEDTLS_HAVE_TIME_DATE
#error "Certificate validity checks must be enabled"
#endif
static const char* TAG="WhaleVoice";
static esp_http_client_handle_t http=nullptr;
static int64_t turn_started_us=0;
static VoiceIO io{};
void whale_voice_bind(VoiceIO ports){io=ports;}
struct Playback {
 ReplyPlayer& player;
 voice::WavStream* wav=nullptr;
 size_t played=0;int64_t started_us=0,first_us=0;
 static bool write(void* context,const uint8_t* pcm,size_t bytes){
  auto*p=static_cast<Playback*>(context);
  if(io.cancelled())return false;
  if(!p->first_us){
   p->first_us=esp_timer_get_time();
   ESP_LOGI(TAG,"TTS_FIRST_PCM: synth_to_pcm_ms=%" PRId64 " turn_to_pcm_ms=%" PRId64,
       (p->first_us-p->started_us)/1000,turn_started_us?(p->first_us-turn_started_us)/1000:-1);
  }
  if(!p->player.enqueue(pcm,bytes,p->wav->pcm_bytes()))return false;
  p->played+=bytes;return true;
 }
};
struct Response {
 int status=0;std::string type;size_t size=0,capacity;unsigned char* data;
 voice::WavStream* stream=nullptr;Playback* playback=nullptr;
 bool wav_seen=false,stream_error=false;
 size_t wav_bytes=0;int64_t started_us=0,first_byte_us=0,last_data_us=0,connect_ms=-1;
 explicit Response(size_t cap=2048):capacity(cap),data(static_cast<unsigned char*>(heap_caps_malloc(cap+1,MALLOC_CAP_8BIT))){}
 bool reserve(size_t needed){
  if (needed<=capacity) return true;
  if (needed>32768) return false;
  const size_t next=std::min<size_t>(32768,std::max(needed,capacity*2));
  void* grown=heap_caps_realloc(data,next+1,MALLOC_CAP_8BIT);
  if(!grown)return false;
  data=static_cast<unsigned char*>(grown);capacity=next;return true;
 }
 void release(){free(data);data=nullptr;}
 ~Response(){release();}
 Response(const Response&)=delete;Response& operator=(const Response&)=delete;
 cJSON* json(){if(!data)return nullptr;data[size]=0;return cJSON_ParseWithLength(reinterpret_cast<char*>(data),size+1);}
};
void whale_voice_close(){if(http){esp_http_client_set_user_data(http,nullptr);esp_http_client_cleanup(http);http=nullptr;}}
// Only the conversation task owns this connection. All requests use open/write/read,
// including GET and JSON, so a complete ASR response can be followed by chat on the same TLS socket.
static bool wait_socket(bool writing, int64_t last_progress) {
    const int fd = esp_http_client_get_socket(http);
    if (fd < 0 || fd >= FD_SETSIZE) return false;
    while (!io.cancelled() && esp_timer_get_time()-last_progress < 20000000) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd,&fds);
        timeval timeout{0,50000};
        int n=select(fd+1,writing?nullptr:&fds,writing?&fds:nullptr,nullptr,&timeout);
        if (n>0) return true;
        if (n<0 && errno!=EINTR) return false;
    }
    return false;
}

static bool accept_body(Response& out, const uint8_t* data, size_t bytes) {
    if(out.stream && out.status==200 && !strncasecmp(out.type.c_str(),"audio/wav",9)) {
        out.wav_seen=true;
        out.wav_bytes+=bytes;
        return out.stream->feed(data,bytes);
    }
    if(!out.reserve(out.size+bytes)) return false;
    memcpy(out.data+out.size,data,bytes);
    out.size+=bytes;
    return true;
}

static esp_err_t exchange_body(const void* body,size_t bytes,bool audio,Response& out) {
    esp_err_t err;
    do {
        if(io.cancelled() || esp_timer_get_time()-out.last_data_us>20000000) return ESP_FAIL;
        err=esp_http_client_open(http,bytes);
        if(err==ESP_ERR_HTTP_EAGAIN) vTaskDelay(1);
    } while(err==ESP_ERR_HTTP_EAGAIN);
    if(err!=ESP_OK) return err;

    // One shared work area for a 4 KiB TLS write or a response read.
    // Only this task may call request(); avoids adding 4 KiB to the caller's stack.
    static int16_t scratch[2048];
    const auto sending=esp_timer_get_time();
    size_t sent=0;
    while(sent<bytes) {
        const size_t count=std::min(sizeof(scratch),bytes-sent);
        const char* src;
        if(audio) {
            if(!static_cast<const PcmSource*>(body)->read(sent/2,scratch,count/2)) return ESP_FAIL;
            src=reinterpret_cast<const char*>(scratch);
        } else {
            src=static_cast<const char*>(body)+sent;
        }
        size_t at=0;
        while(at<count) {
            if(io.cancelled()) return ESP_FAIL;
            errno=0;
            int n=esp_http_client_write(http,src+at,count-at);
            if(n>0) {at+=n;out.last_data_us=esp_timer_get_time();continue;}
            if((n==0 || errno==EAGAIN || errno==EWOULDBLOCK) && wait_socket(true,out.last_data_us)) continue;
            return ESP_FAIL;
        }
        sent+=count;
    }
    const int64_t uploaded=esp_timer_get_time();
    if(audio) ESP_LOGI(TAG,"VOICE_UPLOAD_COMPLETE: bytes=%u send_ms=%" PRId64 " connect_and_send_ms=%" PRId64,
        unsigned(sent),(uploaded-sending)/1000,(uploaded-out.started_us)/1000);

    // A request starts with no response data buffered. Wait on the fd before the first
    // header read to avoid repeatedly polling TLS while the server synthesizes audio.
    if(!wait_socket(false,uploaded)) return ESP_FAIL;
    int64_t len;
    for (;;) {
        if(io.cancelled()) return ESP_FAIL;
        errno=0;
        len=esp_http_client_fetch_headers(http);
        if(len>=0) break;
        if((len!=-ESP_ERR_HTTP_EAGAIN && errno!=EAGAIN && errno!=EWOULDBLOCK) ||
           !wait_socket(false,out.last_data_us)) return ESP_FAIL;
    }
    out.status=esp_http_client_get_status_code(http);
    out.last_data_us=esp_timer_get_time();
    const bool receiving_wav = out.stream && out.status==200 && !strncasecmp(out.type.c_str(),"audio/wav",9);
    if(receiving_wav) ESP_LOGI(TAG,"TTS_WAV_HEADERS: tts_to_headers_ms=%" PRId64,
                              (out.last_data_us-out.playback->started_us)/1000);
    // Always issue a read: fetch_headers may already have cached the entire response.
    for (;;) {
        if(io.cancelled()) return ESP_FAIL;
        errno=0;
        int n=esp_http_client_read(http,reinterpret_cast<char*>(scratch),sizeof(scratch));
        if(n>0) {
            out.last_data_us=esp_timer_get_time();
            if(!accept_body(out,reinterpret_cast<uint8_t*>(scratch),n)) {
                out.stream_error=true;
                return ESP_FAIL;
            }
            continue;
        }
        if(n==0 && esp_http_client_is_complete_data_received(http)) break;
        if(n==0 && errno!=EAGAIN && errno!=EWOULDBLOCK) return ESP_FAIL;
        if((n!=-ESP_ERR_HTTP_EAGAIN && errno!=EAGAIN && errno!=EWOULDBLOCK) ||
           !wait_socket(false,out.last_data_us)) return ESP_FAIL;
    }
    if(audio) ESP_LOGI(TAG,"ASR_SERVER_WAIT: after_upload_ms=%" PRId64,(esp_timer_get_time()-uploaded)/1000);
    return ESP_OK;
}
static bool request(const std::string& path,const char* content,const void* body,size_t bytes,Response& out,const char* id=nullptr){
 if(io.cancelled())return false;
 if(!out.data)return false;
 out.size=0;out.status=0;out.type.clear();
 out.wav_seen=false;out.stream_error=false;out.wav_bytes=0;out.first_byte_us=0;out.connect_ms=-1;
 out.started_us=out.last_data_us=esp_timer_get_time();
 if(out.stream)out.stream->reset(out.playback->played);
 const std::string url=std::string(CLOUD_API_BASE)+path,auth=std::string("Bearer ")+CLOUD_DEVICE_TOKEN;
 esp_http_client_config_t cfg{};cfg.url=url.c_str();cfg.timeout_ms=15000;
 cfg.crt_bundle_attach=esp_crt_bundle_attach;cfg.disable_auto_redirect=true;cfg.keep_alive_enable=true;
 cfg.is_async=true;cfg.buffer_size=4096;
 cfg.user_data=&out;
 cfg.event_handler=[](esp_http_client_event_t* e)->esp_err_t{
  auto*r=static_cast<Response*>(e->user_data);if(!r)return ESP_OK;
  if(io.cancelled()){r->stream_error=true;return ESP_FAIL;}
  if(e->event_id==HTTP_EVENT_ON_CONNECTED)r->connect_ms=(esp_timer_get_time()-r->started_us)/1000;
  if(e->event_id==HTTP_EVENT_ON_HEADER&&e->header_key&&!strcasecmp(e->header_key,"Content-Type"))r->type=e->header_value;
  if(e->event_id==HTTP_EVENT_ON_DATA&&e->data_len>0){
   r->last_data_us=esp_timer_get_time();if(!r->first_byte_us)r->first_byte_us=r->last_data_us;

  }
  return ESP_OK;
 };
 if(!http)http=esp_http_client_init(&cfg);
 if(!http)return false;
 esp_err_t err=esp_http_client_set_user_data(http,&out);
 if(err==ESP_OK)err=esp_http_client_set_url(http,url.c_str());
 if(err==ESP_OK){err=esp_http_client_set_post_field(http,nullptr,0);if(err==ESP_ERR_NOT_FOUND)err=ESP_OK;}
 if(err==ESP_OK)err=esp_http_client_set_method(http,body?HTTP_METHOD_POST:HTTP_METHOD_GET);
 if(err==ESP_OK)err=esp_http_client_set_header(http,"Authorization",auth.c_str());
 if(err==ESP_OK)err=esp_http_client_set_header(http,"Accept","application/json, audio/wav");
 if(err==ESP_OK){err=esp_http_client_set_header(http,"X-Request-ID",id);if(!id&&err==ESP_ERR_NOT_FOUND)err=ESP_OK;}
 if(body&&err==ESP_OK)err=esp_http_client_set_header(http,"Content-Type",content);
 const int64_t started=esp_timer_get_time();
 const bool pcm_upload=body&&content&&!strcmp(content,"audio/pcm");
 if(err==ESP_OK) err=exchange_body(body,bytes,pcm_upload,out);
 if(out.stream_error)err=ESP_FAIL;
 if(err==ESP_OK&&out.wav_seen&&!out.stream->complete())err=ESP_FAIL;
 out.status=esp_http_client_get_status_code(http);out.data[out.size]=0;
 esp_http_client_set_user_data(http,nullptr);esp_http_client_set_post_field(http,nullptr,0);
 ESP_LOGI(TAG,"HTTP_TIMING %s %s status=%d total_ms=%" PRId64 " connect_ms=%" PRId64 " first_byte_ms=%" PRId64 " bytes=%u",
     body?"POST":"GET",path.c_str(),out.status,(esp_timer_get_time()-started)/1000,out.connect_ms,
     out.first_byte_us?(out.first_byte_us-out.started_us)/1000:-1,static_cast<unsigned>(out.size+out.wav_bytes));
 if(err!=ESP_OK){ESP_LOGW(TAG,"Request error: %s; preserve original UUID",esp_err_to_name(err));whale_voice_close();return false;}
 if(!esp_http_client_is_persistent_connection(http)) whale_voice_close();
 return true;
}
static std::string uuid(){uint8_t b[16];esp_fill_random(b,16);b[6]=(b[6]&15)|64;b[8]=(b[8]&63)|128;char s[37];snprintf(s,sizeof(s),"%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);return s;}
static bool equals(cJSON*r,const char*k,const char*v){auto*i=cJSON_GetObjectItemCaseSensitive(r,k);return cJSON_IsString(i)&&!strcmp(i->valuestring,v);}
static std::string field(cJSON*r,const char*k){auto*i=cJSON_GetObjectItemCaseSensitive(r,k);return cJSON_IsString(i)?i->valuestring:"";}
static std::string encode(cJSON*r){char*s=cJSON_PrintUnformatted(r);std::string result=s?s:"";cJSON_free(s);cJSON_Delete(r);return result;}
static void text_log(const char*label,const std::string&text){size_t at=0;while(at<text.size()){size_t end=at+180;if(end>text.size())end=text.size();while(end<text.size()&&(static_cast<unsigned char>(text[end])&0xc0)==0x80)--end;if(end==at)break;ESP_LOGI(TAG,"%s: %s",label,text.substr(at,end-at).c_str());at=end;}}
bool whale_voice_ready(){
 if(strncmp(CLOUD_API_BASE,"https://",8)||!strlen(CLOUD_DEVICE_TOKEN)){
  ESP_LOGE(TAG,"HTTPS device configuration required");return false;
 }
 static bool ntp=false;
 if(!ntp){esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);esp_sntp_setservername(0,"ntp.aliyun.com");esp_sntp_init();ntp=true;}
 for(int i=0;i<100&&!io.cancelled()&&time(nullptr)<1767225600;++i)vTaskDelay(pdMS_TO_TICKS(200));
 if(io.cancelled())return false;
 if(time(nullptr)<1767225600){ESP_LOGE(TAG,"NTP clock not ready");return false;}
 Response response;if(!request("/v1/device/health",nullptr,nullptr,0,response)||response.status!=200)return false;
 cJSON*r=response.json();auto*audio=cJSON_GetObjectItemCaseSensitive(r,"audio");
 auto*asr=cJSON_GetObjectItemCaseSensitive(audio,"transcription");auto*tts=cJSON_GetObjectItemCaseSensitive(audio,"speech");
 bool ok=equals(r,"device_id",CLOUD_DEVICE_ID)&&equals(r,"source_kind","hardware")&&equals(r,"api_version","1.0")&&
 cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r,"ready"))&&cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(asr,"ready"))&&cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(tts,"ready"));
 cJSON_Delete(r);ESP_LOGI(TAG,"Health identity+chat+ASR+TTS=%s",ok?"READY":"NOT_READY");return ok;
}
// Audio responses can be synchronous JSON/WAV or 202; lost responses query the same ID.
static bool audio_request(const char*kind,const char*endpoint,const char*content,const void*body,size_t bytes,Response&out,const std::string& supplied_id=""){
 const std::string id=supplied_id.empty()?uuid():supplied_id,path=std::string("/v1/device/audio/operations/")+kind+"/"+id;
 bool posted=false;int64_t deadline=esp_timer_get_time()+240000000;
 while(esp_timer_get_time()<deadline){
  if(io.cancelled())return false;
  bool ok;
  if(!posted){posted=true;ok=request(endpoint,content,body,bytes,out,id.c_str());}
  else {ok=request(path,nullptr,nullptr,0,out);if(ok&&out.status==404){ok=request(endpoint,content,body,bytes,out,id.c_str());}}
  if(out.stream_error)return false;
  if(ok&&out.status==200)return true;
  if(ok&&out.status!=202&&out.status!=429&&out.status<500){ESP_LOGE(TAG,"%s failed HTTP %d",kind,out.status);return false;}
  for(int elapsed=0;elapsed<1000&&!io.cancelled();elapsed+=50)vTaskDelay(pdMS_TO_TICKS(50));
 }
 ESP_LOGE(TAG,"%s timeout; no new operation created",kind);return false;
}
static bool speak(const std::string&text,int64_t reply_us){
 const int64_t started=esp_timer_get_time();
 const std::string id=uuid();
 cJSON*r=cJSON_CreateObject();cJSON_AddStringToObject(r,"request_id",id.c_str());cJSON_AddStringToObject(r,"text",text.c_str());
 const std::string body=encode(r);Response out;
 ReplyPlayer player(io);
 if(!player.start(started,turn_started_us,reply_us)){ESP_LOGE(TAG,"TTS buffer allocation failed");return false;}
 Playback playback{player};playback.started_us=started;
 std::unique_ptr<voice::WavStream> stream(new(std::nothrow) voice::WavStream(Playback::write,&playback));
 if(!stream)return false;
 playback.wav=stream.get();out.stream=stream.get();out.playback=&playback;
 ESP_LOGI(TAG,"TTS_REQUEST: chars_bytes=%u request_id=%s",static_cast<unsigned>(text.size()),id.c_str());
 if(!audio_request("speech","/v1/device/audio/speech","application/json",body.data(),body.size(),out,id)){
  return false;
 }
 if(strncasecmp(out.type.c_str(),"audio/wav",9)){ESP_LOGE(TAG,"TTS expected WAV");return false;}
 if(!out.wav_seen||!stream->complete()){ESP_LOGE(TAG,"Invalid/incomplete WAV stream");return false;}
 if(!player.finish())return false;
 ESP_LOGI(TAG,"TTS_PLAYED: pcm_bytes=%u total_ms=%" PRId64,static_cast<unsigned>(playback.played),(esp_timer_get_time()-started)/1000);return true;
}
struct ChatPending {uint32_t version;char origin[256],device[65],id[37],body[8192];};
static ChatPending pending{};
static bool loaded=false,chat_durable=false,suppress_pending_audio=false;static std::string session;
static bool save_chat(bool clear=false){
 nvs_handle_t n;if(nvs_open("whale_voice",NVS_READWRITE,&n)!=ESP_OK)return false;
 esp_err_t e=clear?nvs_erase_key(n,"chat"):nvs_set_blob(n,"chat",&pending,sizeof(pending));
 if(clear&&e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
 if(clear&&e==ESP_OK)e=nvs_set_u8(n,"skip_audio",0);
 if(e==ESP_OK)e=nvs_commit(n);
 nvs_close(n);if(clear&&e==ESP_OK)suppress_pending_audio=false;return e==ESP_OK;
}
void whale_voice_cancel_turn(){
 if(!pending.id[0])return;
 suppress_pending_audio=true;
 nvs_handle_t n;if(nvs_open("whale_voice",NVS_READWRITE,&n)!=ESP_OK)return;
 esp_err_t e=nvs_set_u8(n,"skip_audio",1);if(e==ESP_OK)e=nvs_commit(n);nvs_close(n);
 ESP_LOGI(TAG,"CANCEL_REPLY: original operation retained; audio suppressed after standby, saved=%d",e==ESP_OK);
}
static bool load_chat(){
 if(loaded)return true;
 nvs_handle_t n;if(nvs_open("whale_voice",NVS_READWRITE,&n)!=ESP_OK)return false;
 size_t size=sizeof(pending);esp_err_t e=nvs_get_blob(n,"chat",&pending,&size);
 uint8_t skip=0;nvs_get_u8(n,"skip_audio",&skip);suppress_pending_audio=skip!=0;
 char saved_session[65]{};size_t len=sizeof(saved_session);
 esp_err_t se=nvs_get_str(n,"session",saved_session,&len);
 if(se==ESP_OK&&saved_session[0])session=saved_session;
 else if(se==ESP_ERR_NVS_NOT_FOUND){
  session="voice-"+uuid();se=nvs_set_str(n,"session",session.c_str());
  if(se==ESP_OK)se=nvs_commit(n);
 }
 nvs_close(n);if(se!=ESP_OK)return false;
 if(e==ESP_OK){
  if(size!=sizeof(pending)||pending.version!=1||!memchr(pending.origin,0,sizeof(pending.origin))||
     !memchr(pending.device,0,sizeof(pending.device))||!memchr(pending.body,0,sizeof(pending.body))||
     pending.id[36]||strlen(pending.id)!=36||strcmp(pending.origin,CLOUD_API_BASE)||strcmp(pending.device,CLOUD_DEVICE_ID))return false;
 }else if(e==ESP_ERR_NVS_NOT_FOUND)pending={};else return false;
 chat_durable=pending.id[0]!=0;
 loaded=true;return true;
}
static bool finish_chat(bool fresh){
 if(!pending.id[0])return true;
 if(!chat_durable){chat_durable=save_chat();if(!chat_durable)return false;}
 const std::string path=std::string("/v1/device/operations/")+pending.id;
 const int64_t deadline=esp_timer_get_time()+300000000;
 const int64_t chat_started=esp_timer_get_time();
 while(esp_timer_get_time()<deadline){
  if(io.cancelled())return false;
  Response out;bool ok;
  if(fresh){fresh=false;ok=request("/v1/device/chat","application/json",pending.body,strlen(pending.body),out);}
  else {ok=request(path,nullptr,nullptr,0,out);if(ok&&out.status==404)ok=request("/v1/device/chat","application/json",pending.body,strlen(pending.body),out);}
  if(ok&&(out.status==200||out.status==202)){
   cJSON*r=out.json();std::string state=field(r,"state");
   if(state=="succeeded"){
    std::string reply=field(cJSON_GetObjectItemCaseSensitive(r,"result"),"reply_text");cJSON_Delete(r);
    out.release();
    if(reply.empty())return false;
    const int64_t reply_us=esp_timer_get_time();
    text_log("AI_REPLY",reply);
    ESP_LOGI(TAG,"CHAT_RESULT: wait_ms=%" PRId64,(esp_timer_get_time()-chat_started)/1000);
    // Clear only after successful playback; replaying cached reply never regenerates AI.
    if(suppress_pending_audio)ESP_LOGI(TAG,"CANCELLED_REPLY_SKIPPED: no old speech after standby");
    else if(!speak(reply,reply_us))return false;
    if(!save_chat(true))return false;
    pending={};chat_durable=false;return true;
   }
   bool failed=state=="failed"||state=="indeterminate";
   if(failed){
    cJSON*error=cJSON_GetObjectItemCaseSensitive(r,"error");
    ESP_LOGE(TAG,"CHAT_SERVER_ERROR: state=%s code=%s retained_id=%s",state.c_str(),field(error,"code").c_str(),pending.id);
    text_log("SERVER_ERROR",field(error,"message"));
   }
   cJSON_Delete(r);
   if(failed){
    // Terminal server failures are not automatically regenerated. Preserve
    // the ID for inspection, then allow a genuinely new spoken turn.
    nvs_handle_t store;
    if(nvs_open("whale_voice",NVS_READWRITE,&store)!=ESP_OK)return false;
    esp_err_t saved=nvs_set_str(store,"last_failed",pending.id);
    if(saved==ESP_OK)saved=nvs_commit(store);
    nvs_close(store);
    if(saved==ESP_OK&&save_chat(true)){pending={};chat_durable=false;}
    return false;
   }
  }else if(ok&&out.status>=400&&out.status<500&&out.status!=429){ESP_LOGE(TAG,"CHAT HTTP %d; retained",out.status);return false;}
  for(int elapsed=0;elapsed<1000&&!io.cancelled();elapsed+=50)vTaskDelay(pdMS_TO_TICKS(50));
 }
 ESP_LOGE(TAG,"Chat pending; original ID retained, new recording blocked");return false;
}
bool whale_voice_resume(){return load_chat()&&finish_chat(false);}
bool whale_voice_turn(const PcmSource& clip,size_t samples){
 if(!load_chat()||pending.id[0]||samples<1600||samples>clip.size())return false;
 turn_started_us=esp_timer_get_time();
 ESP_LOGI(TAG,"ASR_REQUEST: pcm_ms=%u",static_cast<unsigned>(samples*1000/16000));
 Response asr;
 if(!audio_request("transcription","/v1/device/audio/transcriptions","audio/pcm",&clip,samples*2,asr))return false;
 if(strncasecmp(asr.type.c_str(),"application/json",16))return false;
 cJSON*r=asr.json();const bool silent=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r,"silent"));std::string text=field(r,"text");cJSON_Delete(r);
 asr.release();
 ESP_LOGI(TAG,"ASR_RESULT: wait_ms=%" PRId64,(esp_timer_get_time()-turn_started_us)/1000);
 if(silent||!voice::has_language(text.c_str())){ESP_LOGI(TAG,"ASR_IGNORED: silence/punctuation/non-language; no chat upload; resume listening");return true;}text_log("USER_TEXT",text);
 cJSON*chat=cJSON_CreateObject();const std::string id=uuid();
 cJSON_AddStringToObject(chat,"api_version","1.0");cJSON_AddStringToObject(chat,"request_id",id.c_str());cJSON_AddStringToObject(chat,"session_id",session.c_str());cJSON_AddStringToObject(chat,"text",text.c_str());
 const std::string body=encode(chat);if(body.empty()||body.size()>=sizeof(pending.body)||strlen(CLOUD_API_BASE)>=sizeof(pending.origin)||strlen(CLOUD_DEVICE_ID)>=sizeof(pending.device))return false;
 pending={};pending.version=1;strcpy(pending.origin,CLOUD_API_BASE);strcpy(pending.device,CLOUD_DEVICE_ID);strcpy(pending.id,id.c_str());strcpy(pending.body,body.c_str());
 chat_durable=save_chat();if(!chat_durable)return false;return finish_chat(true);
}
