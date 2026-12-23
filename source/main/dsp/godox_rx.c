/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "godox_rx.h"
#include <string.h>
#include <stdlib.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define GX_HOT IRAM_ATTR
#define GX_DATA DRAM_ATTR
#else
#define GX_HOT
#define GX_DATA
#endif

typedef struct {
    uint32_t shift;
    int16_t history[32];
    unsigned at, seen, count, target;int previous;
    int centre, polarity, locked;uint32_t signal_energy;
    gx_packet_t packet;
} clock_t;
enum { SPS=8 };
static struct {
    gx_emit_fn emit; void *context;
    clock_t clock[SPS];
    int32_t sum_i, sum_q;
    int prev_phase;
    unsigned mixer, fm_at, fm_seen, quiet, filter_at;
    int filter_i[4],filter_q[4];
    uint64_t recent[16];unsigned recent_n;
    int fm_history[SPS];int rolling_fm;
    uint32_t energy_history[SPS],symbol_energy;
    uint64_t expected, now;
    uint32_t power, rejected;
    gx_packet_t pending;
    gx_packet_t choices[SPS*2];
    uint8_t votes[SPS*2],phase_mask[SPS*2];
    unsigned choices_n,candidate_n,choice_overflow;
    int has_pending;
    uint64_t deadline;
} s;
#include "phase_table.h"
static int phase_angle(int y,int x) {
    unsigned hi=(unsigned)abs(x)|(unsigned)abs(y);
    if(!hi)return 0;
    int shift=27-__builtin_clz(hi);
    if(shift>0){x>>=shift;y>>=shift;}
    else{int scale=1<<(-shift);x*=scale;y*=scale;}
    return (int16_t)gx_angles[(y+32)*64+x+32];
}
static int wireless_id(unsigned word){
    unsigned divisor=word?50024u/word:0;
    return divisor>=1&&divisor<=100&&50024u/divisor==word?(int)divisor-1:-1;
}
static void output(void) {
    if(!s.has_pending)return;
    unsigned best=0;
    for(unsigned k=1;k<s.choices_n;++k){
        gx_packet_t *p=&s.choices[k],*b=&s.choices[best];
        if((!p->flags&&b->flags)||((!!p->flags==!!b->flags)&&(s.votes[k]>s.votes[best]||(s.votes[k]==s.votes[best]&&p->quality>b->quality))))best=k;
    }
    s.pending=s.choices[best];unsigned ties=0;
    for(unsigned k=0;k<s.choices_n;++k)if(!!s.choices[k].flags==!!s.pending.flags&&s.votes[k]==s.votes[best])++ties;
    if(ties>1||s.choice_overflow)s.pending.flags|=GX_PHASE_CONFLICT;
    s.pending.phase_votes=s.votes[best];s.pending.phase_candidates=s.candidate_n;s.pending.phase_variants=s.choices_n;
    /* MODE13 exposed wrong bytes with one/two agreeing phases or poor
     * preamble separation. Retain the candidate, without a certain label. */
    if(s.pending.phase_votes<3||s.pending.quality<100)s.pending.flags|=GX_LOW_CONFIDENCE;
    s.emit(s.context,&s.pending);s.recent[s.recent_n++&15]=s.pending.sample;s.has_pending=0;
    s.choices_n=0;s.candidate_n=0;s.choice_overflow=0;
}
static void finish(clock_t *c,unsigned extra) {
    gx_packet_t *p=&c->packet;
    for(unsigned k=0;k<(s.recent_n<16?s.recent_n:16);++k) {
        if(llabs((long long)p->sample-(long long)s.recent[k])<256) {c->count=0;c->shift=0;c->seen=0;++s.rejected;return;}
    }
    p->bits=c->count;p->bytes=(c->count+7)/8;p->flags|=extra;
    p->id_word=((unsigned)p->raw[4]<<8)|p->raw[5];
    p->id_repeat=((unsigned)p->raw[6]<<8)|p->raw[7];p->type=p->raw[8];
    p->wireless_id=wireless_id(p->id_word);
    if(p->id_word!=p->id_repeat) p->flags|=GX_ID_MISMATCH;
    if(p->wireless_id<0) p->flags|=GX_UNKNOWN_ID;
    if(c->target && c->count==c->target) {
        unsigned a=c->count-2,b=c->count-1;
        if(((p->raw[a/8]>>(7-a%8))&1)!=((p->raw[b/8]>>(7-b%8))&1))p->flags|=GX_TRAILER_BAD;
    }
    if(s.has_pending && p->sample>s.pending.sample+256) output();
    if(!s.has_pending){s.pending=*p;s.has_pending=1;}
    unsigned k;
    for(k=0;k<s.choices_n;++k)if(s.choices[k].bits==p->bits&&s.choices[k].flags==p->flags&&!memcmp(s.choices[k].raw,p->raw,p->bytes))break;
    if(k==s.choices_n){
        if(k<SPS*2){s.choices[k]=*p;s.votes[k]=0;s.phase_mask[k]=0;++s.choices_n;}
        else{s.choice_overflow=1;++s.rejected;c->count=0;c->shift=0;c->seen=0;return;}
    }
    unsigned mask=1u<<(c-s.clock);
    if(!(s.phase_mask[k]&mask)){++s.votes[k];++s.candidate_n;s.phase_mask[k]|=mask;}
    if(p->quality>s.choices[k].quality)s.choices[k]=*p;
    s.deadline=s.now+48;
    c->count=0;c->shift=0;c->seen=0;
}
static unsigned field(const uint8_t *data,unsigned at,unsigned count,int invert) {
    unsigned value=0;
    for(unsigned k=0;k<count;++k)value=(value<<1)|(((data[(at+k)/8]>>(7-(at+k)%8))&1)^invert);
    return value;
}
static void sync_header(clock_t *c) {
    int best=-1,best_invert=0,best_offset=0;
    for(unsigned offset=0;offset<8 && c->count>=72+offset;++offset){
        for(int invert=0;invert<2;++invert){
            unsigned a=field(c->packet.raw,32+offset,16,invert),b=field(c->packet.raw,48+offset,16,invert);
            if(a!=b||field(c->packet.raw,offset,32,invert)!=0xaaaaaaaa)continue;
            unsigned type=field(c->packet.raw,64+offset,8,invert);
            int score=(wireless_id(a)>=0?2:0)+(type==0xd5||type==0xa9);
            if(score>best){best=score;best_offset=offset;best_invert=invert;}
        }
    }
    /* A repeated but shifted ID may look valid before the actual last sync bit
     * arrives (notably ID OFF). Wait for all alignments for unknown candidates. */
    if(best>=0 && (best==3||c->count>=80)){
        uint8_t fixed[GX_RAW_MAX]={0};unsigned n=c->count-best_offset;
        for(unsigned j=0;j<n;++j)if(field(c->packet.raw,j+best_offset,1,best_invert))fixed[j/8]|=1u<<(7-j%8);
        memcpy(c->packet.raw,fixed,sizeof(fixed));c->count=n;c->polarity^=best_invert;
        c->packet.sample+=best_offset*16;c->locked=1;
        unsigned type=c->packet.raw[8];c->target=type==0xd5?81:type==0xa9?97:0;
        if(!c->target)c->packet.flags|=GX_UNKNOWN_TYPE;
    }else if(c->count>=80){c->locked=1;c->packet.flags|=GX_PARTIAL|GX_ID_MISMATCH|GX_UNKNOWN_TYPE;}
}
static void bit_clock(unsigned which,int value) {
    clock_t *c=&s.clock[which];
    if(c->count) {
        /* A quiet tail is missing RF, not a run of recovered zero bits.
         * RZ-FSK still has four energized samples per eight-sample symbol. */
        if(s.symbol_energy<(c->signal_energy/64?c->signal_energy/64:1)){if(c->count>=72)finish(c,GX_PARTIAL);else{c->count=0;c->seen=0;c->shift=0;}return;}
        int bit=(value>c->centre)==c->polarity;
        unsigned at=c->count++;
        if(bit)c->packet.raw[at/8]|=1u<<(7-at%8);
        if(!c->locked && c->count>=72)sync_header(c);
        if((c->target&&c->count==c->target)||c->count==256)finish(c,c->target?0:GX_PARTIAL);
        return;
    }
    c->history[c->at++&31]=(int16_t)value;
    if(c->seen<32)++c->seen;
    c->shift=(c->shift<<1)|(value>c->previous);c->previous=value;
    if(c->seen<32 || ((c->shift&0x7fffffff)!=0x2aaaaaaa && (c->shift&0x7fffffff)!=0x55555555))return;
    int64_t a=0,b=0,aa=0,bb=0;
    int first=c->history[c->at&31];
    for(unsigned j=0;j<32;++j) {
        int v=c->history[(c->at+j)&31];
        if(j&1) {b+=v;bb+=(int64_t)v*v;} else {a+=v;aa+=(int64_t)v*v;}
    }
    int ma=a/16,mb=b/16,centre=(ma+mb)/2;
    for(unsigned j=0;j<32;++j) {
        int v=c->history[(c->at+j)&31];
        if((v>centre)!=(((j&1)==0)?ma>mb:mb>ma)) {++s.rejected;return;}
    }
    int separation=abs(ma-mb);
    if(separation<327 || abs(first-centre)<100)return;
    unsigned variance=(unsigned)(aa/16-(int64_t)ma*ma+bb/16-(int64_t)mb*mb);
    c->signal_energy=s.symbol_energy;
    c->centre=centre;c->polarity=ma>mb;c->locked=0;c->target=0;c->count=32;
    memset(&c->packet,0,sizeof(c->packet));memset(c->packet.raw,0xaa,4);
    c->packet.sample=s.now-32*16+2;
    unsigned quality=separation*32/(1+variance/1000);
    c->packet.quality=quality>65535?65535:quality;
    c->packet.cfo_hz=(int32_t)((int64_t)centre*2000000/65536);
    c->packet.power=s.power;
}
static void fm_sample(int i,int q) {
    int phase=phase_angle(q,i);
    int angle=(int16_t)(phase-s.prev_phase);s.prev_phase=phase;
    s.power=(unsigned)(i*i+q*q)/4096;
    if(s.power<2){if(s.quiet<48)++s.quiet;}else s.quiet=0;
    if(s.quiet>=48)for(unsigned k=0;k<SPS;++k)if(s.clock[k].count>=80&&s.clock[k].locked&&!s.clock[k].target)finish(&s.clock[k],GX_PARTIAL);
    s.symbol_energy-=s.energy_history[s.fm_at];s.energy_history[s.fm_at]=(unsigned)(i*i+q*q);s.symbol_energy+=s.energy_history[s.fm_at];
    s.rolling_fm-=s.fm_history[s.fm_at];s.rolling_fm+=angle;
    s.fm_history[s.fm_at]=angle;s.fm_at=(s.fm_at+1)&(SPS-1);
    if(s.fm_seen<SPS)++s.fm_seen;
    if(s.fm_seen<SPS)return;
    bit_clock(s.fm_at,s.rolling_fm/SPS);
    if(s.has_pending&&s.now>s.deadline)output();
}
void gx_init(gx_emit_fn emit,void *context) {
    memset(&s,0,sizeof(s));s.emit=emit;s.context=context;
}
void gx_flush(void) {
    for(unsigned k=0;k<SPS;++k)if(s.clock[k].count>=72)finish(&s.clock[k],GX_PARTIAL);
    output();
}
void gx_gap(uint64_t next) {
    gx_flush();
    gx_emit_fn emit=s.emit;void *context=s.context;uint32_t rejected=s.rejected;
    gx_init(emit,context);s.rejected=rejected;s.expected=next;s.now=next;s.mixer=((next+1)/2)&3;
}
void GX_HOT gx_feed(const int8_t *iq,size_t pairs,uint64_t first) {
    if(first!=s.expected)gx_gap(first);
    int si=0,sq=0;
    for(size_t n=0;n<pairs;++n){si+=iq[n*2];sq+=iq[n*2+1];}
    int dc_i=pairs?si*16/(int)pairs:0,dc_q=pairs?sq*16/(int)pairs:0;
    for(size_t n=first&1;n<pairs;n+=2) {
        int i=iq[n*2]*16-dc_i,q=iq[n*2+1]*16-dc_q;unsigned k=s.mixer++&3;
        int mi=k==0?i:k==1?-q:k==2?-i:q;
        int mq=k==0?q:k==1?i:k==2?-q:-i;
        unsigned f=s.filter_at++&1;
        s.sum_i+=mi-s.filter_i[f];s.sum_q+=mq-s.filter_q[f];s.filter_i[f]=mi;s.filter_q[f]=mq;
        s.now=first+n;
        fm_sample(s.sum_i,s.sum_q);
    }
    s.expected=first+pairs;
}
uint32_t gx_rejected(void) {return s.rejected;}

uint32_t gx_variance(const int8_t *iq,size_t pairs) {
    int si=0,sq=0;uint32_t energy=0;
    for(size_t n=0;n<pairs;++n){int i=iq[2*n],q=iq[2*n+1];si+=i;sq+=q;energy+=i*i+q*q;}
    uint64_t numerator=(uint64_t)energy*pairs-(int64_t)si*si-(int64_t)sq*sq;
    return numerator*256/((uint64_t)pairs*pairs);
}
uint32_t gx_band_power(const int8_t *iq,size_t pairs){
    uint32_t energy=0,groups=0;
    for(size_t n=0;n+12<pairs;n+=16){
        int i=iq[2*n]-iq[2*(n+4)]+iq[2*(n+8)]-iq[2*(n+12)];
        int q=iq[2*n+1]-iq[2*(n+4)+1]+iq[2*(n+8)+1]-iq[2*(n+12)+1];
        energy+=i*i+q*q;++groups;
    }
    return groups?(uint64_t)energy*16/groups:0;
}
