#pragma once
#include <stdbool.h>
#include <stdint.h>
// For CH10 (2428 MHz) sampled at LO 2424 MHz, 16 MS/s.
// The dump-engine convention puts our signal at -Fs/4. Multiplying
// by 1,j,-1,-j makes the narrowband component coherent. Compare its
// power with total energy; a pass only nominates a window for decoding.
static inline int gx_ten(unsigned v){return (int)((v&1023)^512)-512;}
static inline bool ch10_candidate(const uint32_t *x,unsigned words){
    // Probe every 25.75 us, both halves of a 2 us probe. Use a
    // sliding sum so a burst between the old FFT probes isn't lost.
    enum { STRIDE=412, N=6 };
    unsigned num[N]={0},den[N]={0},a=0,b=0,slot=0;
    for(unsigned off=0;off+32<=words;off+=STRIDE){
        unsigned matched=0,total=0;
        for(unsigned half=0;half<32;half+=16){
            int u=0,v=0;
            for(unsigned k=0;k<16;k+=4){
                const uint32_t *p=x+off+half+k;
                int i0=gx_ten(p[0]),q0=gx_ten(p[0]>>10);
                int i1=gx_ten(p[1]),q1=gx_ten(p[1]>>10);
                int i2=gx_ten(p[2]),q2=gx_ten(p[2]>>10);
                int i3=gx_ten(p[3]),q3=gx_ten(p[3]>>10);
                u+=i0-q1-i2+q3;v+=q0+i1-q2-i3;
                total+=i0*i0+q0*q0+i1*i1+q1*q1+i2*i2+q2*q2+i3*i3+q3*q3;
            }
            matched+=(unsigned)(u*u+v*v)/16;
        }
        a=a-num[slot]+matched;b=b-den[slot]+total;
        num[slot]=matched;den[slot]=total;
        if(++slot==N)slot=0;
        // Worst-case sum is 6*32*2*512^2. Use 32-bit arithmetic.
        if(off>=(N-1)*STRIDE && a*20u>b*3u)return true;
    }
    return false;
}
