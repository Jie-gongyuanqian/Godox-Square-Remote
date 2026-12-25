static bool query_cmd(const char *cmd){
 return !strcmp(cmd,"state")||!strcmp(cmd,"config get")||!strcmp(cmd,"step")||!strcmp(cmd,"hss");
}
static const char *apply(Profile c,unsigned mask,bool sync,bool fast){
 if(!valid_profile(&c))return "RANGE";
 if(scanning())return "SCANNING";
 if(!mask)return "OFF";
 st.sent&=~mask;
 // Persist the pre-HSS snapshot before the first radio change. Only clear it after a successful exit.
 if(c.hss&&!st.cfg.hss){
    const char *err=persist(c);
    if(err)return err;
 }
 if(!broadcast(&c,mask,sync,fast,emit_frame,pause_ms))return "TX_FAILED";
 if(fast){st.cfg=c;dirty=true;}  // one commit on release rather than one per repeat
 else {const char *err=persist(c);if(err)return err;}
 st.sent|=mask;return NULL;
}
#include "groups.inc"
#include "scenes.inc"
static const char *dispatch(const char *cmd){
 Profile c=st.cfg;
 if(remote_cmd&&!c.usb)return "USB_LOCKED";
 if(query_cmd(cmd))return NULL;
 if(!remote_cmd&&!strcmp(cmd,"lock")){
    save_lock(!st.locked);return NULL;
 }
 if(st.locked)return "LOCKED";
 if(scanning())return "SCANNING";
 if(!remote_cmd&&!strcmp(cmd,"scan"))return scan_start()?NULL:"BUSY";
 if(!strcmp(cmd,"solo off"))return audition(0);
 if(!strncmp(cmd,"solo ",5)&&strlen(cmd)==6&&cmd[5]>='A'&&cmd[5]<'A'+NGR)
    return audition(1u<<(cmd[5]-'A'));
 if(!strncmp(cmd,"config save ",12)&&strlen(cmd)==13&&cmd[12]>='1'&&cmd[12]<'1'+SLOTS)
    return save_scene(cmd[12]-'1');
 if(!strncmp(cmd,"set preset ",11)&&strlen(cmd)==12&&cmd[11]>='1'&&cmd[11]<'1'+SLOTS)
    return recall_scene(cmd[11]-'1');
 if(!strcmp(cmd,"sync")||!strcmp(cmd,"set apply"))
    return st.solo?send_audition(operating(&st),visible(&c),true,false):apply(c,visible(&c),true,false);
 if(!strncmp(cmd,"step ",5)){
    int v=step_value(cmd+5);
    if(!v)return "STEP";
    c.step=v;return persist(c);
 }
 // Only the solo target can be edited. Group edits, address changes,
 // linked adjustments and imports wait for explicit exit or a preset.
 if(st.solo){
   bool adjust_one=!strncmp(cmd,"set ",4)&&strlen(cmd)>=9&&cmd[5]==' '&&cmd[6]=='-'&&cmd[7]==' ';
   bool fast=!remote_cmd&&(!strncmp(cmd,"fast ",5)||!strncmp(cmd,"end ",4));
   if(!adjust_one&&!fast&&strncmp(cmd,"test ",5))return "SOLO_ACTIVE";
   c=operating(&st);
 }
 if(!strcmp(cmd,"hss on")||!strcmp(cmd,"hss off")){
    transition(&c,!strcmp(cmd,"hss on"));
    return apply(c,visible(&c),true,false);
 }
 if(!strncmp(cmd,"group ",6))return group_cmd(c,cmd+6);
 if(!remote_cmd&&!strncmp(cmd,"pref ",5))return local_pref(c,cmd+5);
 if(!strncmp(cmd,"config put ",11)||!strncmp(cmd,"config replace ",15)){
   bool replace=cmd[7]=='r';
   if(!parse_cfg(cmd+(replace?15:11),&c))return "INVALID_CONFIG";
#if HEADLESS_USB_ONLY
   // A screenless device has no local control to re-enable its only transport.
   if(!c.usb)return "USB_REQUIRED";
#endif
   if(st.cfg.hss&&(!c.hss||memcmp(c.pre_hss_power,st.cfg.pre_hss_power,NGR)||
       c.ch!=st.cfg.ch||c.id!=st.cfg.id||c.x!=st.cfg.x||c.active!=st.cfg.active||c.basic!=st.cfg.basic))return "HSS_PROFILE";
   unsigned removed=visible(&st.cfg)&~visible(&c);
   if(removed&&!replace)return "REMOVE_FIRST";
   const char *err=removed?retire(c,removed):persist(c);
   if(!err)st.sent=0;
   return err;
 }
 if(!strcmp(cmd,"set both")||!strcmp(cmd,"set dark")||!strcmp(cmd,"set Aonly")||!strcmp(cmd,"set Bonly")){
   unsigned desired=!strcmp(cmd,"set both")?3:!strcmp(cmd,"set Aonly")?1:!strcmp(cmd,"set Bonly")?2:0;
   if(desired&~visible(&c))return "GROUP";
   c.live.on=desired;
   effective(&c);return apply(c,visible(&c),false,false);
 }
 if(!strncmp(cmd,"mode ",5)&&strlen(cmd)>=8&&cmd[6]==' '&&(!strcmp(cmd+7,"M")||!strcmp(cmd+7,"OFF"))){
    int g=cmd[5]-'A';const char *err=update(&c,g,'-',cmd+7);
    if(err)return err;
    return apply(c,1u<<g,false,false);
 }
 if(!remote_cmd&&(!strncmp(cmd,"fast ",5)||!strncmp(cmd,"end ",4))){
   bool fast=*cmd=='f';const char *s=cmd+(fast?5:4);
   if(strlen(s)!=(fast?3u:1u)||(*s!='*'&&(*s<'A'||*s>='A'+NGR)))return "GROUP";
   if(st.solo&&*s=='*')return "SOLO_ACTIVE";
   unsigned mask=(*s=='*'?visible(&c):1u<<(*s-'A'))&c.live.on;
   if(st.solo&&mask!=st.solo)return "SOLO_ACTIVE";
   if(fast){
     if(s[1]!=' '||(s[2]!='+'&&s[2]!='-'))return "BAD_COMMAND";
     const char *err=adjust(&c,mask,s[2]=='+'?1:-1,true);
     if(err)return err;
   }
   return st.solo?send_audition(c,mask,false,fast):apply(c,mask,false,fast);
 }
 if(!strcmp(cmd,"set link +")||!strcmp(cmd,"set link -")){
    unsigned mask=c.live.on&visible(&c);
    const char *why=adjust(&c,mask,cmd[9]=='+'?1:-1,false);
    if(why)return why;
    return apply(c,mask,false,false);
 }
 if(!strncmp(cmd,"set ",4)&&strlen(cmd)>=9&&cmd[5]==' '&&cmd[7]==' '){
    int g=cmd[4]-'A';
    if(st.solo&&(g<0||g>=NGR||st.solo!=(1u<<g)))return "SOLO_ACTIVE";
    const char *why=update(&c,g,cmd[6],cmd+8);
    if(why)return why;
    return st.solo?send_audition(c,st.solo,false,false):apply(c,1u<<g,false,false);
 }
 if(!strncmp(cmd,"test ",5)){
   int g=-1;
   if(strcmp(cmd+5,"all")){
     if(strlen(cmd)!=6||cmd[5]<'A'||cmd[5]>='A'+NGR)return "GROUP";
     g=cmd[5]-'A';
   }
   if(!c.live.on||(g>=0&&!(c.live.on&(1<<g))))return "OFF";
   if(esp_timer_get_time()-last_test<4000000)return "COOLDOWN";
   last_test=esp_timer_get_time();st.sent=0;
   if(!test_run(&c,g,emit_frame,pause_ms))return "CHECK_LIGHTS";
   st.sent=visible(&c);return NULL;
 }
 return "BAD_COMMAND";
}
