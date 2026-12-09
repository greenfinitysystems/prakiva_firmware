#pragma once
#include "md.h"
inline int mbedtls_pkcs5_pbkdf2_hmac_ext(int,const unsigned char *password,size_t n,const unsigned char *salt,size_t saltN,unsigned int iterations,uint32_t outputN,unsigned char *out){
    if(hostCryptoFail)return -1;BCRYPT_ALG_HANDLE algorithm=nullptr;
    if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)<0)return -1;
    NTSTATUS status=BCryptDeriveKeyPBKDF2(algorithm,const_cast<PUCHAR>(password),ULONG(n),const_cast<PUCHAR>(salt),ULONG(saltN),iterations,out,outputN,0);BCryptCloseAlgorithmProvider(algorithm,0);return status<0?-1:0;
}
