#pragma once
#include <stdint.h>
#define ROUNDS 16
#include "quiet.h"
#define SAMPLES (PASSES*BLOCK_SAMPLES)
typedef struct {int state,top[3],hits[3];} Survey;
#ifndef STUDIO_SIM
extern Survey survey;
#else
static Survey survey;
#endif
static inline int progress(void){return __atomic_load_n(&survey.state,__ATOMIC_ACQUIRE);}
static inline void publish_scan(int n){__atomic_store_n(&survey.state,n,__ATOMIC_RELEASE);}
static inline int scanning(void){return progress()>0;}
static inline int scan_start(void){
 int prev=progress();
 return prev<=0&&__atomic_compare_exchange_n(&survey.state,&prev,1,0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED);
}
// 16 MS/s, 32-sample windows. Sum three adjacent 500 kHz bins.
static inline uint32_t band_energy(const uint32_t *iq,int len,int bin){
 static const int c[32]={64,63,59,53,45,36,24,12,0,-12,-24,-36,-45,-53,-59,-63,-64,-63,-59,-53,-45,-36,-24,-12,0,12,24,36,45,53,59,63};
 uint64_t power=0;
 for(int start=0;start+32<=len;start+=32){
  for(int f=bin-1;f<=bin+1;f++){
   int re=0,im=0;
   for(int k=0;k<32;k++){
    uint32_t w=iq[start+k];int i=(int)((w&1023)^512)-512,q=(int)(((w>>10)&1023)^512)-512;
    int x=c[(k*f)&31],y=c[(k*f+8)&31];
    re+=i*x-q*y;im+=q*x+i*y;
   }
   power+=((int64_t)re*re+(int64_t)im*im)>>16;
  }
 }
 return (uint32_t)(power/(len/32));
}
