#include "scratch_cipher.h"
#include "esp_random.h"
#include "mbedtls/platform_util.h"

bool ScratchCipher::start() {
    if (ready_) return true;
    uint8_t key[16];
    esp_fill_random(key,sizeof(key));
    mbedtls_aes_init(&aes_);
    ready_ = mbedtls_aes_setkey_enc(&aes_,key,128) == 0;
    mbedtls_platform_zeroize(key,sizeof(key));
    if (!ready_) mbedtls_aes_free(&aes_);
    return ready_;
}

void ScratchCipher::clear() {
    if (ready_) mbedtls_aes_free(&aes_);
    ready_ = false;
}

bool ScratchCipher::apply(size_t offset, const uint8_t *src, uint8_t *dst, size_t bytes) const {
    if (!ready_) return false;
    uint8_t counter[16]{}, stream[16]{};
    size_t block = offset / 16;
    for (int i = 15; block; --i, block >>= 8)
        counter[i] = uint8_t(block);
    size_t skip = offset % 16, pos = 0;
    if (skip) {
        uint8_t zeros[16]{}, ignored[16];
        if (mbedtls_aes_crypt_ctr(&aes_, skip, &pos, counter, stream, zeros, ignored))
            return false;
    }
    return mbedtls_aes_crypt_ctr(&aes_, bytes, &pos, counter, stream, src, dst) == 0;
}

