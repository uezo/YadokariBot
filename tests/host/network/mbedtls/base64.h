#pragma once

#include <cstddef>
#include <cstring>

inline int mbedtls_base64_encode(unsigned char* dst, size_t capacity, size_t* length,
                                 const unsigned char* src, size_t size) {
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (capacity < ((size + 2) / 3) * 4 + 1) return -1;
    size_t n = 0;
    for (size_t i = 0; i < size; i += 3) {
        const unsigned a = src[i];
        const unsigned b = i + 1 < size ? src[i + 1] : 0;
        const unsigned c = i + 2 < size ? src[i + 2] : 0;
        dst[n++] = alphabet[a >> 2];
        dst[n++] = alphabet[((a & 3) << 4) | (b >> 4)];
        dst[n++] = i + 1 < size ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
        dst[n++] = i + 2 < size ? alphabet[c & 63] : '=';
    }
    dst[n] = 0;
    *length = n;
    return 0;
}

// One known PCM fixture for the receive path. Other inputs simulate decode failure.
inline int mbedtls_base64_decode(unsigned char* dst, size_t capacity, size_t* length,
                                 const unsigned char* src, size_t size) {
    constexpr unsigned char pcm[] = {0x00, 0x10, 0x00, 0xf0};
    if (capacity < sizeof(pcm) || size != 8 || std::memcmp(src, "ABAA8A==", size)) return -1;
    std::memcpy(dst, pcm, sizeof(pcm));
    *length = sizeof(pcm);
    return 0;
}
