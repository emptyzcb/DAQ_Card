#pragma once
#include "mbedtls/aes.h"
#include <cstddef>
#include <cstdint>

// Each storage session uses its own volatile key; byte offsets select CTR blocks.
class ScratchCipher {
public:
    ScratchCipher() = default;
    ScratchCipher(const ScratchCipher&) = delete;
    ScratchCipher& operator=(const ScratchCipher&) = delete;
    ~ScratchCipher() { clear(); }
    bool start();
    void clear();
    bool apply(size_t offset, const uint8_t* src, uint8_t* dst, size_t bytes) const;
private:
    mutable mbedtls_aes_context aes_{};
    bool ready_ = false;
};
