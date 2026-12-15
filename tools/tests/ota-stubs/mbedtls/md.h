#pragma once
#include <cstddef>
#include <cstring>
constexpr int MBEDTLS_MD_SHA256=6;
struct mbedtls_md_info_t {};
inline const mbedtls_md_info_t *mbedtls_md_info_from_type(int){static mbedtls_md_info_t info;return &info;}
// Crypto acceptance is injected here. Real ECDSA/tamper tests run through OpenSSL
// in check_product_workspace.py; this harness exercises production identity policy.
inline int mbedtls_md(const mbedtls_md_info_t*,const unsigned char*,size_t,unsigned char *out){memset(out,0,32);return 0;}
