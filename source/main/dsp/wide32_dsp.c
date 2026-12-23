/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "wide32_dsp.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "channels.inc"
#define PI 3.14159265358979323846f
#ifdef ESP_PLATFORM
#include "dsps_dotprod.h"
#include "esp_err.h"
#endif
static unsigned fir(unsigned rate,float *h,unsigned taps){
    float sum=0,fc=650000.0f/rate;
    for(unsigned k=0;k<taps;++k){float t=(float)k-(taps-1)/2;
        h[k]=(t?sinf(2*PI*fc*t)/(PI*t):2*fc)*(.54f-.46f*cosf(2*PI*k/(taps-1)));sum+=h[k];}
    for(unsigned k=0;k<taps;++k)h[k]/=sum;
    return taps;
}
unsigned w32_fir(unsigned rate,float *h){return fir(rate,h,rate==80000000?193:rate==40000000?97:41);}
static int dot(const int16_t *a,const int16_t *b,unsigned n){
#ifdef ESP_PLATFORM
    int16_t result;ESP_ERROR_CHECK(dsps_dotprod_s16_ae32(a,b,&result,n,1));return result;
#else
    int sum=0x3fff;for(unsigned k=0;k<n;++k)sum+=a[k]*b[k];return sum>>14;
#endif
}
void w32_copy_words(const w32_span_t *source,unsigned parts,unsigned at,unsigned count,uint32_t *out){
    for(unsigned p=0;p<parts&&count;++p){const w32_span_t *s=&source[p];if(at>=s->count){at-=s->count;continue;}
        while(at<s->count&&count){unsigned first=(s->first+at)%s->span,n=s->span-first;
            if(n>s->count-at)n=s->count-at;
            if(n>count)n=count;
            memcpy(out,s->words+first,n*4);out+=n;count-=n;at+=n;}
        at=0;
    }
}
void w32_unpack(const w32_span_t *source,unsigned parts,unsigned at,unsigned count,int16_t *out){
    for(unsigned p=0;p<parts&&count;++p){const w32_span_t *s=&source[p];if(at>=s->count){at-=s->count;continue;}
        while(at<s->count&&count){unsigned first=(s->first+at)%s->span,n=s->span-first;
            if(n>s->count-at)n=s->count-at;
            if(n>count)n=count;
            for(unsigned k=0;k<n;++k){uint32_t w=s->words[first+k];*out++=(int)((w&1023)^512)-512;*out++=(int)(((w>>10)&1023)^512)-512;}
            count-=n;at+=n;}
        at=0;
    }
}
unsigned w32_ddc(const uint32_t *raw,unsigned count,unsigned rate,int offset,int8_t *iq,unsigned capacity,int16_t *workspace){
    w32_span_t source={raw,0,count,count};return w32_ddc_spans(&source,1,rate,offset,iq,capacity,workspace);
}
/* Four internal-RAM coefficient entries cover two active channel candidates.
 * Only the decoder task calls DDC. No RF bank ownership is changed here. */
typedef struct {unsigned rate,taps,coarse,age;int offset;int16_t ci[386],cq[386];} coeff_t;
static coeff_t coeffs[4];static unsigned coeff_age;
static coeff_t *coefficients(unsigned rate,int offset,unsigned coarse){
    coeff_t *oldest=&coeffs[0];
    for(unsigned i=0;i<4;++i){coeff_t *c=&coeffs[i];
        if(c->age&&c->rate==rate&&c->offset==offset&&c->coarse==coarse){c->age=++coeff_age;return c;}
        if(c->age<oldest->age)oldest=c;
    }
    coeff_t *c=oldest;float h[193];c->rate=rate;c->offset=offset;c->coarse=coarse;c->age=++coeff_age;
    c->taps=coarse?fir(rate,h,rate==80000000?97:rate==40000000?49:21):w32_fir(rate,h);
    for(unsigned k=0;k<c->taps;++k){float a=-2*PI*offset*1000.0f*k/rate;
        int re=lroundf(h[k]*16384*cosf(a)),im=lroundf(h[k]*16384*sinf(a));
        c->ci[2*k]=re;c->ci[2*k+1]=-im;c->cq[2*k]=im;c->cq[2*k+1]=re;}
    return c;
}
static unsigned ddc(const w32_span_t *source,unsigned parts,unsigned rate,int offset,int8_t *iq,unsigned capacity,int16_t *workspace,int coarse){
    unsigned count=0;for(unsigned p=0;p<parts;++p)count+=source[p].count;

    coeff_t *c=coefficients(rate,offset,coarse);unsigned taps=c->taps,dec=rate/(coarse?1000000:4000000);
    static const int16_t nr[16]={16384,15137,11585,6270,0,-6270,-11585,-15137,-16384,-15137,-11585,-6270,0,6270,11585,15137};
    static const int16_t nq[16]={0,-6270,-11585,-15137,-16384,-15137,-11585,-6270,0,6270,11585,15137,16384,15137,11585,6270};
    unsigned out=0,base=0;int step=coarse?(((offset/250)%4+4)%4)*4:((offset/250+2)%16+16)%16;
    while(base+taps<=count&&out<capacity){
        unsigned n=count-base;if(n>2048)n=2048;
        /* Each IQ word is unpacked once per tile. All hot MACs use internal RAM. */
        w32_unpack(source,parts,base,n,workspace);
        unsigned at=0;
        for(;at+taps<=n&&out<capacity;at+=dec){
            int ri=dot(workspace+2*at,c->ci,2*taps),rq=dot(workspace+2*at,c->cq,2*taps);unsigned phase=(out*step)&15;
            int i=(ri*nr[phase]-rq*nq[phase])>>16,q=(rq*nr[phase]+ri*nq[phase])>>16;
            iq[out*2]=i<-128?-128:i>127?127:i;iq[out*2+1]=q<-128?-128:q>127?127:q;++out;
        }
        base+=at;
    }
    return out;
}

unsigned w32_ddc_spans(const w32_span_t *source,unsigned parts,unsigned rate,int offset,int8_t *iq,unsigned capacity,int16_t *workspace){return ddc(source,parts,rate,offset,iq,capacity,workspace,0);}
unsigned w32_coarse(const w32_span_t *source,unsigned parts,unsigned rate,int offset,int8_t *iq,unsigned capacity,int16_t *workspace){return ddc(source,parts,rate,offset,iq,capacity,workspace,1);}
static int normalized_fm(const int8_t *iq,unsigned n){
    int a=iq[2*n],b=iq[2*n+1],c=iq[2*n-2],d=iq[2*n-1];
    int energy=a*a+b*b+c*c+d*d;
    return energy<8?-32768:(b*c-a*d)*65520/energy;
}
float w32_fm_variance(const int8_t *iq,unsigned pairs){
    int sum=0;int64_t squares=0;unsigned count=0;
    for(unsigned n=1;n<pairs;++n){int f=normalized_fm(iq,n);if(f==-32768)continue;sum+=f;squares+=(int64_t)f*f;++count;}
    if(count<32)return 1;
    float mean=(float)sum/count,v=((float)squares/count-mean*mean)/(32760.0f*32760.0f);return v>0?v:0;
}
unsigned w32_preamble_errors(const int8_t *iq,unsigned pairs,int16_t *work,float *variance){
    int sum=0;int64_t squares=0;unsigned valid=0;
    for(unsigned n=1;n<pairs;++n){int f=normalized_fm(iq,n);work[n-1]=f;if(f!=-32768){sum+=f;squares+=(int64_t)f*f;++valid;}}
    float mean=valid?(float)sum/valid:0,v=valid?((float)squares/valid-mean*mean)/(32760.0f*32760.0f):1;
    *variance=v>0?v:0;
    if(valid<128)return 32;
    int center=sum/(int)valid,rolling=0;unsigned invalid=0,best=32,seen[4]={0};uint32_t bits[4]={0};
    for(unsigned n=0;n+1<pairs;++n){
        int f=work[n];if(f==-32768)++invalid;else rolling+=f;
        if(n>=4){f=work[n-4];if(f==-32768)--invalid;else rolling-=f;}
        unsigned phase=n&3;
        if(n<3||invalid){seen[phase]=0;bits[phase]=0;continue;}
        bits[phase]=(bits[phase]<<1)|(rolling>center*4);if(seen[phase]<32)++seen[phase];
        if(seen[phase]>=32){unsigned errors=__builtin_popcount(bits[phase]^0xaaaaaaaa);if(errors>16)errors=32-errors;if(errors<best)best=errors;}
    }
    return best;
}

void w32_score_channels(const float *power,unsigned rate,unsigned lo,unsigned span,w32_candidate_t out[32]){
    const unsigned nfft=W32_DETECT_NFFT,scale=80000000/rate;memset(out,0,32*sizeof(*out));
    for(unsigned ch=0;ch<32;++ch){out[ch].channel=ch+1;
        for(unsigned v=0;v<2;++v){unsigned f=w32_frequencies[v][ch];if(abs((int)f-(int)lo*1000)>=(int)span)continue;
            out[ch].eligible=1;int bin=lroundf(((int)lo*1000-(int)f)*1000.0f*nfft/rate),best=bin;float signal=0,noise=1;
            for(int d=-(int)(2*scale);d<=(int)(2*scale);++d){int b=(bin+d)&(nfft-1);if(power[b]>signal){signal=power[b];best=bin+d;}}
            for(int d=3*scale;d<=4*(int)scale;++d)noise+=power[(bin+d)&(nfft-1)]+power[(bin-d)&(nfft-1)];
            float score=signal/(noise/(2*(scale+1)));
            if(score>out[ch].score){out[ch].score=score;out[ch].variant=v;out[ch].rf_khz=lo*1000.0f-(float)best*rate/(nfft*1000.0f);}
        }
    }
}
unsigned w32_locate(unsigned channel,unsigned variant,int cfo_hz){
    if(!channel||channel>32||variant>1)return 0;
    float measured=w32_frequencies[variant][channel-1]-cfo_hz/1000.0f,nearest=1e20f;unsigned located=0;
    for(unsigned ch=0;ch<32;++ch)for(unsigned v=0;v<2;++v){float d=fabsf(measured-w32_frequencies[v][ch]);if(d<nearest){nearest=d;located=ch+1;}}
    return located==channel&&nearest<=200?channel:0;
}
