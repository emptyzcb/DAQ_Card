#include "feedback_audio.h"
#include "mock_voices/Power_on.h"
#include "bsp_board.h"
#include "esp_log.h"
esp_err_t play_feedback(feedback::Kind kind){
    static int16_t pcm[256];
    const size_t length=feedback::samples(kind);
    ESP_LOGI("FEEDBACK", "%s",kind==feedback::Kind::Ready?"READY_DING_DONG":kind==feedback::Kind::WifiConnected?"WIFI_CONNECTED":"STANDBY_LONG_TAIL");
    for(size_t offset=0;offset<length;){
        const size_t count=length-offset>256?256:length-offset;
        for(size_t i=0;i<count;++i)pcm[i]=feedback::sample(kind,offset+i);
        const esp_err_t err=bsp_play_audio_stream(reinterpret_cast<uint8_t*>(pcm),count*2);
        if(err!=ESP_OK){bsp_audio_stop_immediate();return err;}
        offset+=count;
    }
    return bsp_audio_stop();
}

esp_err_t play_boot_prompt() {
    ESP_LOGI("FEEDBACK","BOOT_VOICE");
    const esp_err_t err=bsp_play_audio_stream(Power_on, Power_on_len);
    return err==ESP_OK ? bsp_audio_stop() : err;
}
