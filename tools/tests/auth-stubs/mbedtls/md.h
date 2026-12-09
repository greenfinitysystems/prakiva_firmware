#pragma once
// Host crypto substitute uses Windows' real HMAC-SHA256 implementation. Production
// source still links the pinned mbedTLS implementation on ESP32.
#include <windows.h>
#include <bcrypt.h>
#include <vector>
#include <cstdint>
#include <atomic>
extern std::atomic_bool hostCryptoFail;
constexpr int MBEDTLS_MD_SHA256=6;
struct mbedtls_md_info_t{};
struct mbedtls_md_context_t {BCRYPT_ALG_HANDLE algorithm=nullptr;std::vector<uint8_t> key,data;};
inline const mbedtls_md_info_t *mbedtls_md_info_from_type(int){static mbedtls_md_info_t info;return hostCryptoFail?nullptr:&info;}
inline void mbedtls_md_init(mbedtls_md_context_t *ctx){ctx->algorithm=nullptr;}
inline int mbedtls_md_setup(mbedtls_md_context_t *ctx,const mbedtls_md_info_t*,int){if(hostCryptoFail)return -1;return BCryptOpenAlgorithmProvider(&ctx->algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)<0?-1:0;}
inline int mbedtls_md_hmac_starts(mbedtls_md_context_t *ctx,const uint8_t *key,size_t n){ctx->key.assign(key,key+n);return hostCryptoFail?-1:0;}
inline int mbedtls_md_hmac_reset(mbedtls_md_context_t *ctx){ctx->data.clear();return hostCryptoFail?-1:0;}
inline int mbedtls_md_hmac_update(mbedtls_md_context_t *ctx,const uint8_t *data,size_t n){ctx->data.insert(ctx->data.end(),data,data+n);return hostCryptoFail?-1:0;}
inline int mbedtls_md_hmac_finish(mbedtls_md_context_t *ctx,uint8_t *out){
    if(hostCryptoFail)return -1;BCRYPT_HASH_HANDLE hash=nullptr;
    if(BCryptCreateHash(ctx->algorithm,&hash,nullptr,0,ctx->key.data(),ULONG(ctx->key.size()),0)<0)return -1;
    NTSTATUS status=BCryptHashData(hash,ctx->data.data(),ULONG(ctx->data.size()),0);if(status>=0)status=BCryptFinishHash(hash,out,32,0);BCryptDestroyHash(hash);return status<0?-1:0;
}
inline void mbedtls_md_free(mbedtls_md_context_t *ctx){if(ctx->algorithm)BCryptCloseAlgorithmProvider(ctx->algorithm,0);ctx->algorithm=nullptr;if(!ctx->key.empty())SecureZeroMemory(ctx->key.data(),ctx->key.size());if(!ctx->data.empty())SecureZeroMemory(ctx->data.data(),ctx->data.size());ctx->key.clear();ctx->data.clear();}
