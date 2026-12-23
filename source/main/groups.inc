// Removal is a radio operation. Never hide a group before its OFF frame succeeds.
// The callback only confirms local playback, not reception at a lamp.
static const char *retire(Profile next,unsigned removed){
 if(!valid_profile(&next))return "RANGE";
 if(removed&~visible(&st.cfg))return "GROUP";
 st.sent&=~removed;
 bool first=true;
 for(int g=0;g<NGR;g++)if(removed&(1u<<g)){
   if(!first)pause_ms(GROUP_GAP);
   first=false;
   if(!one_group(&st.cfg,g,false,false,emit_frame,pause_ms))return "TX_FAILED";
 }
 if(removed&&st.cfg.hss){
   pause_ms(GROUP_GAP);
   if(!b3(true,emit_frame))return "TX_FAILED";
 }
 const char *err=persist(next);
 if(!err)st.sent&=visible(&next);
 return err;
}
static const char *group_cmd(Profile c,const char *op){
 if(*op<'A'||*op>'D'||op[1]!=' ')return "GROUP";
 unsigned g=*op-'A',bit=1u<<g;op+=2;
 bool exists=c.active&bit;
 if(!strcmp(op,"remove")){
    if(!exists)return "GROUP";
    if(c.n==1)return "LAST_GROUP";
    c.active&=~bit;c.n--;c.live.on&=~bit;
    return retire(c,bit);
 }
 if(!strncmp(op,"role ",5)&&strlen(op)==6&&op[5]>='0'&&op[5]<='4'){
    c.role[g]=op[5]-'0';return persist(c);
 }
 bool add=!strncmp(op,"add ",4);
 if(!add&&strncmp(op,"type ",5))return "BAD_COMMAND";
 op+=add?4:5;
 if(strlen(op)!=1||(*op!='L'&&*op!='S'&&*op!='X'))return "PROFILE";
 if(add&&exists)return "ACTIVE";
 if(c.hss&&profile_code(&c,g)!=*op)return "HSS_PROFILE";
 choose_profile(&c,g,*op);
 if(add){
    c.active|=bit;c.n++;c.live.on&=~bit;
    // Retired addresses start muted. Reset stale values only for a fresh addition.
    if(!c.hss){
      c.live.p[g]=60;
    }
 }
 if(!valid_profile(&c))return "PROFILE_CONFLICT";
 const char *err=persist(c);
 if(!err)st.sent&=~bit;
 return err;
}
static const char *local_pref(Profile c,const char *op){
 if(!strcmp(op,"factory")){
    if(c.hss)return "HSS_PROFILE";
    // The former address is still in st.cfg during the OFF sequence.
    const char *err=retire(factory,visible(&c));
    if(!err){st.sent=0;memset(st.logs,0,sizeof st.logs);st.log_rev++;}
    return err;
 }
 if(!strcmp(op,"usb"))c.usb=!c.usb;
 else if(!strcmp(op,"idle"))c.idle=c.idle==30?60:c.idle==60?0:30;
 else if(!strcmp(op,"idle-"))c.idle=c.idle==30?0:c.idle==60?30:60;
 else if(!strcmp(op,"bright+"))c.brightness=(c.brightness+1)%3;
 else if(!strcmp(op,"bright-"))c.brightness=(c.brightness+2)%3;
 else if(!strcmp(op,"ch+")||!strcmp(op,"ch-")||!strcmp(op,"id+")||!strcmp(op,"id-")){
    if(c.hss)return "HSS_PROFILE";
    int dv=op[2]=='+'?1:-1;
    if(*op=='c')c.ch=1+(c.ch-1+32+dv)%32;
    else c.id=(c.id+100+dv)%100;
    st.sent=0;
 }else return "BAD_COMMAND";
 return persist(c);
}
