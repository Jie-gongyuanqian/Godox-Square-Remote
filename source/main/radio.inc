typedef bool (*Emit)(tx_frame_t);
typedef void (*Delay)(int);
// In addition to the waits, each waveform takes time to build and start.
enum { MODE_GAP=22, GROUP_GAP=32, HSS_GAP=32, REPEAT_GAP=31 };
static inline bool b3(bool on,Emit send){
 return send((tx_frame_t){0xa9,0x50b300u|(unsigned)on});
}
static inline bool one_group(const Profile *c,int g,bool on,bool repeat,Emit send,Delay wait){
 unsigned base=(10u+g)<<16;
 int v=on?encode(ext(c,g),c->live.p[g]):255;
 if(v<0)return false;
 if(on){
    if(!send((tx_frame_t){0xa9,base|0xb101u}))return false;
    wait(MODE_GAP);
 }
 tx_frame_t power={0xa9,base|0xbc00u|(unsigned)v};
 if(!send(power))return false;
 if(repeat){wait(REPEAT_GAP);return send(power);}
 return true;
}
// Sync includes OFF rows. B3 00 goes first on exit, B3 01 always goes last in HSS.
static inline bool broadcast(const Profile *c,unsigned mask,bool sync,bool fast,Emit send,Delay wait){
 if(!valid_profile(c)||!mask||(mask&~visible(c)))return false;
 if(sync&&!c->hss){if(!b3(false,send))return false;wait(HSS_GAP);}
 bool ok=true,first=true;
 for(int on=0;on<2;on++)for(int i=0;i<NGR;i++){
    int bit=1<<i;
    if(!(mask&bit)||!!(c->live.on&bit)!=on)continue;
    if(!first)wait(GROUP_GAP);
    first=false;
    if(!one_group(c,i,on,!fast,send,wait))ok=false;
 }
 if(c->hss){wait(GROUP_GAP);if(!b3(true,send))ok=false;}
 return ok;
}
static inline bool test_run(const Profile *c,int sel,Emit send,Delay wait){
 if(!valid_profile(c)||sel< -1||sel>=NGR||!c->live.on||(sel>=0&&!(c->live.on&(1<<sel))))return false;
 unsigned use=sel<0?c->live.on:1u<<sel;
 Profile temp=*c;temp.live.on=use;
 bool ok=broadcast(&temp,visible(c),false,false,send,wait);
 if(ok){wait(85);ok=send((tx_frame_t){0xd5,9});} // exactly one trigger, never retry
 wait(220);
 unsigned restore=ok?(visible(c)&~use):visible(c);
 if(restore&&!broadcast(c,restore,false,false,send,wait))ok=false;
 return ok;
}
