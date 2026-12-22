/* SPDX-License-Identifier: GPL-2.0-only
 * Private TEST-ONLY in-memory fixture transfer, not a radio credential ABI. */
#ifndef VANILLA_SYNTHETIC_CHAIN_PROOF_H
#define VANILLA_SYNTHETIC_CHAIN_PROOF_H
#if !defined(__linux__) || defined(__SWITCH__) || !defined(VANILLA_EXPERIMENTAL_CHAIN_HOST)
#error "Synthetic chain proof is Linux test-only"
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define FIXTURE_PROOF_FD 3
#define FIXTURE_PROOF_SIZE 50
static const uint8_t fixture_magic[8]={'D','R','C','F','I','X','0','1'};
static inline void fixture_forget(void *p,size_t n){volatile uint8_t *q=p;while(n--)*q++=0;}
static inline void fixture_encode(uint8_t p[FIXTURE_PROOF_SIZE],const uint8_t mac[6],const uint8_t symbols[4],const uint8_t key[32]){
 memcpy(p,fixture_magic,8);memcpy(p+8,mac,6);memcpy(p+14,symbols,4);memcpy(p+18,key,32);
}
static inline int fixture_decode(const uint8_t p[FIXTURE_PROOF_SIZE],const uint8_t mac[6],const uint8_t symbols[4],uint8_t key[32]){
 fixture_forget(key,32);
 if(memcmp(p,fixture_magic,8)||memcmp(p+8,mac,6)||memcmp(p+14,symbols,4))return 0;
 /* This is ONLY the established synthetic known fixture, never accept live credentials. */
 for(unsigned i=18;i<FIXTURE_PROOF_SIZE;i++)if(p[i]!=0x55)return 0;
 memcpy(key,p+18,32);return 1;
}
#endif
