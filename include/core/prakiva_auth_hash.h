#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cstring>
namespace prakiva {
constexpr uint32_t AUTH_PBKDF2_ITERATIONS=100000;
constexpr size_t AUTH_SALT_BYTES=16,AUTH_HASH_BYTES=32,AUTH_PASSWORD_BYTES=64;
inline void clearAuthBytes(void *buffer,size_t bytes){volatile uint8_t *p=static_cast<volatile uint8_t*>(buffer);while(bytes--)*p++=0;}
// PBKDF2-HMAC-SHA256, one 32-byte output block. Hmac must implement digest(data,n,out).
// Same parameters/output as the existing stored credentials; batching does not reduce cost.
struct AuthPbkdf2 {
    uint8_t u[AUTH_HASH_BYTES]={},output[AUTH_HASH_BYTES]={};uint32_t rounds=0;
    template<class Hmac> bool begin(Hmac &hmac,const uint8_t salt[AUTH_SALT_BYTES]) {
        uint8_t block[AUTH_SALT_BYTES+4]={};memcpy(block,salt,AUTH_SALT_BYTES);block[sizeof(block)-1]=1;
        bool ok=hmac.digest(block,sizeof(block),u);clearAuthBytes(block,sizeof(block));
        if(!ok)return false;
        memcpy(output,u,sizeof(output));rounds=1;return true;
    }
    template<class Hmac> bool step(Hmac &hmac,uint32_t batch) {
        uint8_t next[AUTH_HASH_BYTES]={};
        while(batch--&&rounds<AUTH_PBKDF2_ITERATIONS){if(!hmac.digest(u,sizeof(u),next)){clearAuthBytes(next,sizeof(next));return false;}memcpy(u,next,sizeof(u));for(size_t i=0;i<sizeof(output);++i)output[i]^=u[i];++rounds;}
        clearAuthBytes(next,sizeof(next));return true;
    }
    bool complete()const{return rounds==AUTH_PBKDF2_ITERATIONS;}
    void clear(){clearAuthBytes(this,sizeof(*this));}
};
}
