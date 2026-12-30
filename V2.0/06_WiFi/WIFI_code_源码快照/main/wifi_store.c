/* Control key stays local. Domain separation keeps stored profiles and
 * provisioning messages distinct. The default NVS partition is shared. */
#include "esp_random.h"
#include "mbedtls/md.h"
#include "mbedtls/gcm.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"
#include "control.local.h"
#include "wifi_store.h"
#include "wifi_slots.h"

_Static_assert(sizeof(IRONLINK_KEY)-1==32,"Check the unique board key in control.local.h");
static const char *const names[2]={"sta_a","sta_b"};
static nvs_handle_t handle;
static uint8_t board[3];
static IlSlots slots;
static int writable;

int il_hmac256(const uint8_t *data,unsigned n,uint8_t *out)
{
    const mbedtls_md_info_t *sha=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return sha && mbedtls_md_hmac(sha,(const uint8_t*)IRONLINK_KEY,32,data,n,out)==0;
}

static int start_cipher(mbedtls_gcm_context *ctx,const char *label)
{
    uint8_t key[32];
    mbedtls_gcm_init(ctx);
    int ok=il_hmac256((const uint8_t*)label,strlen(label),key) &&
        !mbedtls_gcm_setkey(ctx,MBEDTLS_CIPHER_ID_AES,key,256);
    mbedtls_platform_zeroize(key,sizeof key);
    return ok;
}

static int decrypt_record(const IlRecord *r,IlProfile *p,const char *label)
{
    mbedtls_gcm_context ctx;
    int ok=start_cipher(&ctx,label) &&
        !mbedtls_gcm_auth_decrypt(&ctx,sizeof *p,r->iv,sizeof r->iv,(const uint8_t*)r,7,
                                  r->tag,sizeof r->tag,r->body,(uint8_t*)p);
    mbedtls_gcm_free(&ctx);
    if (!ok) mbedtls_platform_zeroize(p,sizeof *p);
    return ok;
}
int il_open_setup(const IlRecord *r,IlProfile *p)
{
    return decrypt_record(r,p,IL_CONFIG_KEY_LABEL);
}
static int open_slot(const IlRecord *r,IlProfile *p)
{
    return decrypt_record(r,p,IL_STORE_KEY_LABEL);
}
static int seal_slot(IlRecord *r,const IlProfile *p)
{
    esp_fill_random(r->iv,sizeof r->iv);
    mbedtls_gcm_context ctx;
    int ok=start_cipher(&ctx,IL_STORE_KEY_LABEL) &&
        !mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,sizeof *p,r->iv,sizeof r->iv,
                                   (const uint8_t*)r,7,(const uint8_t*)p,r->body,sizeof r->tag,r->tag);
    mbedtls_gcm_free(&ctx);
    return ok;
}
static int read_slot(unsigned i,IlRecord *r)
{
    size_t len=sizeof *r;
    esp_err_t err=nvs_get_blob(handle,names[i],r,&len);
    if (err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND && err!=ESP_ERR_NVS_INVALID_LENGTH)
        writable=0;  /* an unreadable slot may contain the only good record */
    return err==ESP_OK && len==sizeof *r;
}
static void discard_slot(unsigned i)
{
    esp_err_t err=nvs_erase_key(handle,names[i]);
    if ((err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND) || nvs_commit(handle)!=ESP_OK) writable=0;
}
static int write_slot(unsigned i,const IlRecord *r)
{
    if (!writable || nvs_set_blob(handle,names[i],r,sizeof *r)!=ESP_OK) return 0;
    if (nvs_commit(handle)==ESP_OK) return 1;
    discard_slot(i);
    return 0;
}
static const IlSlotOps ops={read_slot,write_slot,seal_slot,open_slot,discard_slot};

int il_store_init(const uint8_t id[3],IlProfile *defaults)
{
    memcpy(board,id,3);
    writable=nvs_open("ironlink",NVS_READWRITE,&handle)==ESP_OK;
    if (!writable && nvs_open("ironlink",NVS_READONLY,&handle)!=ESP_OK) return 0;
    il_slots_load(&slots,&ops,board,defaults);
    return writable;
}
int il_store_available(void) {return writable;}
int il_store_save(const IlProfile *p)
{
    return writable && il_slots_save(&slots,&ops,board,p);
}
