#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "txv1/tx_core.h"

enum { NGR=4, SLOTS=4, CFG_SIZE=640, CMD_SIZE=736 };
typedef struct {uint8_t on,p[NGR];} Levels;
// The older NVS record had exactly three Levels after live.
typedef struct {
 uint8_t ch,id,n,x;
 uint16_t idle;
 Levels live,slot[3];
 uint8_t step,hss,pre_hss_power[NGR];
 uint8_t active,basic,role[NGR],brightness,usb;
} Legacy;
enum { V21_BYTES=offsetof(Legacy,step), V22_BYTES=offsetof(Legacy,active), V23_BYTES=sizeof(Legacy) };
_Static_assert(V21_BYTES==26 && V22_BYTES==32 && V23_BYTES==40,"legacy NVS layout");
typedef struct {
 uint8_t ch,id,n,x;
 uint16_t idle;
 Levels live,slot[SLOTS];
 uint8_t step,hss,pre_hss_power[NGR];
 uint8_t active,basic,role[NGR],brightness,usb;
 uint8_t slot_active[SLOTS],slot_hss; // visibility per scene, HSS bits by slot
} Profile;
_Static_assert(offsetof(Profile,step)==31 && offsetof(Profile,slot_active)==45 &&
               sizeof(Profile)==50,"pad24 layout");
static const Profile factory={
#if HEADLESS_USB_ONLY
 .ch=10,.id=7,.n=2,.x=1,.idle=0,.basic=0,
#else
 .ch=1,.id=0,.n=2,.idle=30,.basic=3,
#endif
 .live={3,{60,60,60,60}},
 .slot={{1,{50,60,60,60}}, {3,{50,60,60,60}}, {7,{50,60,60,60}}, {15,{60,60,60,60}}},
 .step=3,.active=3,.brightness=1,.usb=1,.slot_active={1,3,7,15}
};
static inline unsigned group_count(unsigned v){return __builtin_popcount(v);}
static inline void upgrade(Profile *c,int version){
 if(version<23){
   c->active=c->n>=1&&c->n<=4?(1u<<c->n)-1:0;
   c->brightness=1;c->usb=1;
 }
 if(version<24){
   for(int i=0;i<3;i++)c->slot_active[i]=c->active;
   c->slot_hss=0;c->slot[3]=factory.slot[3];c->slot_active[3]=15;
 }
}
static inline bool from_legacy(const Legacy *src,size_t bytes,Profile *out){
 if(bytes!=V21_BYTES&&bytes!=V22_BYTES&&bytes!=V23_BYTES)return false;
 Profile c={.step=3};
 memcpy(&c,src,V21_BYTES);
 memcpy((uint8_t*)&c+offsetof(Profile,step),(const uint8_t*)src+V21_BYTES,bytes-V21_BYTES);
 upgrade(&c,bytes==V23_BYTES?23:bytes==V22_BYTES?22:21);
 *out=c;return true;
}
// Index is tenths below full. Bytes below 1/128 are from the two independent runs.
static const uint8_t standard_tail[]={0x46,0x47,0x48,0x49,0x4a,0x4b,0x4c,0x4d,0x4e,0x4f,0x50};
typedef struct {uint8_t p,wire;} Level;
static const Level low[]={
    {73,0x49},{77,0x4d},{80,0x50},{83,0x53},{87,0x57},{90,0x5a},
    {93,0x5d},{97,0x61},{100,0x64}
};
static inline int encode(bool x,int p){
 if(p<0||p>100)return -1;
 if(!x)return p<70?p:p<=80?standard_tail[p-70]:-1;
 if(p<=70)return p%10==0||p%10==3||p%10==7?p:-1;
 for(unsigned i=0;i<sizeof(low)/sizeof(*low);i++)if(low[i].p==p)return low[i].wire;
 return -1;
}
static inline void text_power(char *out,size_t cap,int p){
 int den=1<<((p+9)/10);
 if(p%10)snprintf(out,cap,"1/%d+0.%d",den,10-p%10);
 else snprintf(out,cap,"1/%d",den);
}
static inline int read_power(bool x,const char *s){
 for(int p=0;p<=100;p++)if(encode(x,p)>=0){
   char a[18];text_power(a,sizeof a,p);if(!strcmp(a,s))return p;
 }
 return -1;
}
static inline const char *step_text(int step){
 return step==10?"1.0":step==3?"0.3":"0.1";
}
static inline int step_value(const char *s){
 return !strcmp(s,"1.0")?10:!strcmp(s,"0.3")?3:!strcmp(s,"0.1")?1:0;
}
static inline unsigned visible(const Profile *c){return c->active;}
static inline bool ext(const Profile *c,int g){return !!(c->x&(1u<<g));}
static inline char profile_code(const Profile *c,int g){
 return ext(c,g)?'X':(c->basic&(1u<<g))?'L':'S';
}
static inline bool choose_profile(Profile *c,int g,char kind){
 unsigned bit=1u<<g;
 if(kind!='L'&&kind!='S'&&kind!='X')return false;
 c->basic=kind=='L'?c->basic|bit:c->basic&~bit;
 c->x=kind=='X'?c->x|bit:c->x&~bit;return true;
}
static inline int limit(const Profile *c,int g){
 return ext(c,g)?(c->hss?40:100):(c->basic&(1u<<g))?70:80;
}
static inline bool levels_ok(const Profile *c,const Levels *l,unsigned enabled){
 if(!enabled||enabled>15||(l->on&~enabled))return false;
 for(int i=0;i<NGR;i++)if(encode(ext(c,i),l->p[i])<0||((c->basic&(1<<i))&&l->p[i]>70))return false;
 return true;
}
static inline bool valid_profile(const Profile *c){
 if(!c->ch||c->ch>32||c->id>99||!c->active||c->active>15||group_count(c->active)!=c->n||
    c->x>15||c->basic>15||(c->basic&c->x)||c->brightness>2||c->usb>1||
    (c->idle&&c->idle<15)||c->idle>1800||!levels_ok(c,&c->live,c->active)||c->hss>1||c->slot_hss>15||
    (c->step!=1&&c->step!=3&&c->step!=10))return false;
 for(int i=0;i<NGR;i++){
    if(c->role[i]>4||(c->pre_hss_power[i]>70&&(c->basic&(1u<<i))))return false;
    if(c->hss?encode(ext(c,i),c->pre_hss_power[i])<0:c->pre_hss_power[i]!=0)return false;
    if((c->live.on&(1u<<i))&&c->live.p[i]>limit(c,i))return false;
 }
 for(int i=0;i<SLOTS;i++)if(!levels_ok(c,&c->slot[i],c->slot_active[i]))return false;
 return true;
}
static inline void effective(Profile *c){
 for(int i=0;i<NGR;i++)
   if((c->live.on&(1u<<i))&&c->live.p[i]>limit(c,i))c->live.p[i]=limit(c,i);
}
static inline void transition(Profile *c,bool enable){
 if(enable==c->hss)return;  // idempotent ON never replaces the snapshot
 if(enable){
    memcpy(c->pre_hss_power,c->live.p,NGR);c->hss=1;effective(c);
 }else{
    memcpy(c->live.p,c->pre_hss_power,NGR);memset(c->pre_hss_power,0,NGR);c->hss=0;
 }
}
#include "settings.inc"
static inline int delta_for(const Profile *c,int g,int direction,int step){
 if(!ext(c,g)||step==10)return -direction*step;
 int p=c->live.p[g],q=p;
 do{q-=direction;}while(q>=0&&q<=100&&encode(true,q)<0);
 return q-p;
}
// All unmuted receivers get the same requested step. Clamp each independently.
// A compact receiver uses the next real third stop (3, 4, 3 tenths).
static inline const char *adjust(Profile *c,unsigned mask,int direction,bool fast){
 mask&=visible(c)&c->live.on;
 if(!mask)return "OFF";
 int step=fast?10:c->step;
 if(step==1&&(c->x&mask))step=3;
 int shared=-direction*step;
 for(int g=0;g<NGR;g++)if((mask&(1u<<g))&&ext(c,g)){
   int delta=delta_for(c,g,direction,step),q=c->live.p[g]+delta;
   if(q>=0&&q<=limit(c,g)){shared=delta;break;}
 }
 Profile d=*c;
 bool any=false,blocked_hss=false;
 for(int i=0;i<NGR;i++)if(mask&(1u<<i)){
   int delta=ext(c,i)?delta_for(c,i,direction,step):shared;
   int p=c->live.p[i]+delta,cap=limit(c,i);
   if(p<0)p=0;
   if(p>cap)p=cap;
   if(encode(ext(c,i),p)<0)return "RANGE";
   if(p==c->live.p[i]){
     blocked_hss|=c->hss&&ext(c,i)&&direction<0;
     continue;
   }
   d.live.p[i]=p;any=true;
 }
 if(!any)return blocked_hss?"HSS_LIMIT":"LIMIT";
 *c=d;return NULL;
}
static inline const char *update(Profile *c,int g,char kind,const char *op){
 if(g<0||g>=NGR||!(visible(c)&(1u<<g)))return "GROUP";
 int bit=1<<g;
 if(kind=='-')kind=profile_code(c,g);
 if(kind!='S'&&kind!='L'&&kind!='X')return "PROFILE";
 bool x=kind=='X';
 if(c->hss&&kind!=profile_code(c,g))return "HSS_PROFILE";
 Profile d=*c;choose_profile(&d,g,kind);
 if(!strcmp(op,"off")||!strcmp(op,"OFF"))d.live.on&=~bit;
 else if(!strcmp(op,"+")||!strcmp(op,"-")){
   if(encode(x,d.live.p[g])<0)return "RANGE";
   const char *err=adjust(&d,bit,*op=='+'?1:-1,false);
   if(err)return err;
 }else{
   if(strcmp(op,"on")&&strcmp(op,"M")){
     int p=read_power(x,op);
     if(p<0)return "RANGE";
     if(p>limit(&d,g))return x&&d.hss?"HSS_LIMIT":"LIMIT";
     d.live.p[g]=p;
   }
   d.live.on|=bit;effective(&d);
 }
 if(!valid_profile(&d))return "PROFILE_CONFLICT";
 *c=d;return NULL;
}
#include "radio.inc"
