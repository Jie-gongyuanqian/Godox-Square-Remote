// Compact canonical wire JSON. The host normalizes indented or reordered backups.
#define LEVEL_FMT "[%d,%d,%d,%d,%d]"
#define LVARGS(l) (l).on,(l).p[0],(l).p[1],(l).p[2],(l).p[3]
static inline int dump_version(const Profile *c,char out[CFG_SIZE],int version){
 int n=snprintf(out,CFG_SIZE,"{\"v\":%u,\"ch\":%d,\"id\":%d,\"n\":%d,\"x\":%d,\"idle\":%d,\"live\":" LEVEL_FMT ",\"presets\":[",
    version,c->ch,c->id,c->n,c->x,c->idle,LVARGS(c->live));
 for(int i=0;i<(version==24?SLOTS:3);i++)
    n+=snprintf(out+n,CFG_SIZE-n,"%s" LEVEL_FMT,i?",":"",LVARGS(c->slot[i]));
 out[n++]=']';
 if(version>=22){
    n+=snprintf(out+n,CFG_SIZE-n,",\"step_ev\":%s,\"hss_enabled\":%s,\"groups\":[",step_text(c->step),c->hss?"true":"false");
    for(int i=0;i<(version>=23?NGR:c->n);i++)n+=snprintf(out+n,CFG_SIZE-n,"%s{\"muted\":%s}",i?",":"",(c->live.on&(1u<<i))?"false":"true");
    n+=snprintf(out+n,CFG_SIZE-n,"],\"pre_hss_power\":");
    const uint8_t *p=c->pre_hss_power;
    if(c->hss)n+=snprintf(out+n,CFG_SIZE-n,"[%d,%d,%d,%d]",p[0],p[1],p[2],p[3]);
    else n+=snprintf(out+n,CFG_SIZE-n,"null");
 }
 if(version>=23)n+=snprintf(out+n,CFG_SIZE-n,",\"active\":%u,\"basic\":%u,\"roles\":[%u,%u,%u,%u],\"brightness\":%u,\"usb\":%s",
    c->active,c->basic,c->role[0],c->role[1],c->role[2],c->role[3],c->brightness,c->usb?"true":"false");
 if(version==24)n+=snprintf(out+n,CFG_SIZE-n,",\"preset_active\":[%d,%d,%d,%d],\"preset_hss\":%d",
    c->slot_active[0],c->slot_active[1],c->slot_active[2],c->slot_active[3],c->slot_hss);
 out[n++]='}';out[n]=0;return n;
}
static inline int dump_cfg(const Profile *c,char out[CFG_SIZE]){return dump_version(c,out,24);}
static inline bool take(const char **in,const char *key){
 size_t n=strlen(key);if(strncmp(*in,key,n))return false;
 *in+=n;return true;
}
static inline bool take_num(const char **in,const char *pre,unsigned *v){
 if(!take(in,pre))return false;
 const char *s=*in;
 if(*s<'0'||*s>'9')return false;
 unsigned a=0;
 do{a=a*10+(*s++-'0');if(a>1800)return false;}while(*s>='0'&&*s<='9');
 *in=s;*v=a;return true;
}
static inline bool parse_cfg(const char *s,Profile *out){
 Profile c={.step=3};char canon[CFG_SIZE];const char *in=s;unsigned u;
 int version=take(&in,"{\"v\":21")?21:take(&in,"{\"v\":22")?22:take(&in,"{\"v\":23")?23:take(&in,"{\"v\":24")?24:0;
 if(!version)return false;
 #define GET(k,f,cap) do{if(!take_num(&in,k,&u)||u>cap)return false;f=u;}while(0)
 GET(",\"ch\":",c.ch,32);GET(",\"id\":",c.id,99);GET(",\"n\":",c.n,4);
 GET(",\"x\":",c.x,15);GET(",\"idle\":",c.idle,1800);
 for(int i=0;i<=(version==24?SLOTS:3);i++){
   Levels *l=i?&c.slot[i-1]:&c.live;
   GET(!i?",\"live\":[":i==1?"],\"presets\":[[":"],[",l->on,15);
   for(int g=0;g<NGR;g++)GET(",",l->p[g],100);
 }
 if(!take(&in,"]]"))return false;
 if(version>=22){
    if(!take(&in,",\"step_ev\":"))return false;
    if(take(&in,"1.0"))c.step=10;
    else if(take(&in,"0.1"))c.step=1;
    else if(!take(&in,"0.3"))return false;
    if(!take(&in,",\"hss_enabled\":"))return false;
    if(take(&in,"true"))c.hss=1;else if(!take(&in,"false"))return false;
    if(!take(&in,",\"groups\":["))return false;
    for(int i=0;i<(version>=23?NGR:c.n);i++){
       if(i&&!take(&in,","))return false;
       if(!take(&in,(c.live.on&(1u<<i))?"{\"muted\":false}":"{\"muted\":true}"))return false;
    }
    if(!take(&in,"],\"pre_hss_power\":"))return false;
    if(c.hss){
      for(int i=0;i<NGR;i++)GET(i?",":"[",c.pre_hss_power[i],100);
      if(!take(&in,"]"))return false;
    }else if(!take(&in,"null"))return false;
 }
 if(version>=23){
    GET(",\"active\":",c.active,15);GET(",\"basic\":",c.basic,15);
    for(int i=0;i<NGR;i++)GET(i?",":",\"roles\":[",c.role[i],4);
    GET("],\"brightness\":",c.brightness,2);
    if(take(&in,",\"usb\":true"))c.usb=1;
    else if(!take(&in,",\"usb\":false"))return false;
 }else{
    if(c.n<2||!c.id||!c.idle)return false;
 }
 if(version==24){
    for(int i=0;i<SLOTS;i++)GET(i?",":",\"preset_active\":[",c.slot_active[i],15);
    GET("],\"preset_hss\":",c.slot_hss,15);
 }else upgrade(&c,version);
 #undef GET
 if(strcmp(in,"}")||!valid_profile(&c)||dump_version(&c,canon,version)>=CFG_SIZE||strcmp(s,canon))return false;
 *out=c;return true;
}
