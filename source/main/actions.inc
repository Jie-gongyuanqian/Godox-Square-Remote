static bool wait_close;
static void show(enum Page next){
 page=next;focus=0;resetting=false;notice_until=0;
 linked=0;touching=false;
 pwr_guard=now()+650000;
 paint();
}
static int profile_index(int g){
 char k=profile_code(&view.cfg,g);return k=='L'?0:k=='S'?1:2;
}
static void quick(int group){
 origin=page;edit=group;adding=!active(group);
 show(QUICK);focus=profile_index(group);
}
static void group_role(int g){
 post("group %c role %d",'A'+g,(view.cfg.role[g]+1)%5);
}
static void menu_focus(int delta){
 focus=(focus+delta+4)%4;paint();
}
static void open_tile(int i){
 show((enum Page)(GROUPS+i));
 if(page==GROUPS)focus=sel;
}
static void template_change(int g,int dv){
 post("group %c type %c",'A'+g,"LSX"[(profile_index(g)+dv+3)%3]);
}
static void activate(int id,bool hold){
 if(view.locked){if(hold&&id==UNLOCK)post("lock");return;}
 if(id==NONE||pending||view.busy)return;
 if(hold){
    if(page==PRESETS&&id>=SLOT&&id<SLOT+SLOTS){focus=id-SLOT;post("config save %d",focus+1);}
    else if(view.solo&&id>=CARD&&id<MUTE+NGR)note("请先退出 SOLO",SOFT);
    else if(id>=CARD&&id<MUTE+4)quick((id-CARD)%4);
    else if(id==HEADER&&!scanning()){post("scan");survey_running=1;note("正在扫频",PALE);}
    return;
 }
 if(id==BACK||id==CLOSE){
    show(id==CLOSE||page==MENU||page==PRESETS?HOME:page==QUICK?origin:MENU);return;
 }
 if(id==LOCK){post("lock");return;}
 if(scanning())return;
 if(id>=TILE&&id<TILE+4){open_tile(id-TILE);return;}
 if(id>=CARD&&id<CARD+NGR){
    int g=id-CARD;
    if(view.solo){
       if(g!=sel){
          if(view.cfg.live.on&(1u<<g))post("solo %c",'A'+g);
          else note("此组已关，请先退出 SOLO",SOFT);
       }
    }else{sel=g;linked=0;paint();}
    return;
 }
 if(id>=MUTE&&id<MUTE+4){
    if(view.solo){note("请先退出 SOLO",SOFT);return;}
    sel=id-MUTE;
    post("mode %c %s",'A'+sel,(view.cfg.live.on&(1u<<sel))?"OFF":"M");
    return;
 }
 if(page==PRESETS&&id>=SLOT&&id<SLOT+SLOTS){
    focus=id-SLOT;linked=0;post("set preset %d",focus+1);wait_close=pending;return;
 }
 if(id>=SELECT&&id<SELECT+4){focus=id-SELECT;paint();return;}
 if(id>=TYPE&&id<TYPE+4){focus=id-TYPE;template_change(focus,1);return;}
 if(id>=TAG&&id<TAG+4){focus=id-TAG;group_role(focus);return;}
 if(id>=SWITCH&&id<SWITCH+4){
    focus=id-SWITCH;
    if(active(focus))post("group %c remove",'A'+focus);
    else post("group %c add %c",'A'+focus,profile_code(&view.cfg,focus));
    return;
 }
 if(id>=CHOOSE&&id<CHOOSE+3){
    focus=id-CHOOSE;
    if(!adding)post("group %c type %c",'A'+edit,"LSX"[focus]);
    paint();return;
 }
 if(id>=LOGROW&&id<LOGROW+3){focus=id-LOGROW;paint();return;}
 switch(id){
 case HAMBURGER:show(MENU);break;
 case HEADER:show(RADIO);break;
 case SCAN:post("scan");survey_running=1;note("正在扫频",PALE);break;
 case HSS:post(view.cfg.hss?"hss off":"hss on");break;
 case SYNC:post("sync");note("同步中",PALE);break;
 case STEP:post("step %s",view.cfg.step==10?"0.3":view.cfg.step==3?"0.1":"1.0");break;
 case ADD:if(view.cfg.n<4)quick(member(15&~view.cfg.active));break;
 case REMOVE:
    if(page==QUICK&&!adding&&view.cfg.n>1){
       post("group %c remove",'A'+edit);wait_close=pending;
    }
    break;
 case ROLE:group_role(edit);break;
 case PRESET_KEY:perf_input(5);show(PRESETS);break;
 case SOLO:
    linked=0;
    if(view.solo)post("solo off");
    else post("solo %c",'A'+sel);
    break;
 case LINK:
    if(view.solo){note("请先退出 SOLO",SOFT);break;}
    if(!view.cfg.live.on){note("请先开启灯组",PALE);break;}
    perf_input(4);linked=!linked;paint();
    note(linked?"联调已开启的灯组":"已结束联调",FG);break;
 case PLUS:case MINUS:change(id==PLUS);break;
 case CHFOCUS:case IDFOCUS:focus=id-CHFOCUS;paint();break;
 case CHINC:case CHDEC:case IDINC:case IDDEC:
    focus=id>=IDDEC;post("pref %s%c",focus?"id":"ch",id==CHINC||id==IDINC?'+':'-');break;
 case USBSW:post("pref usb");break;
 case IDLE:case BRIGHT:
    resetting=false;focus=id==BRIGHT;post(focus?"pref bright+":"pref idle");break;
 case RESET:resetting=true;reset_until=now()+7500000;paint();break;
 case CANCEL:resetting=false;paint();break;
 case OK:
    if(page==SYSTEM&&resetting&&now()>reset_until-7000000&&now()<reset_until){
       resetting=false;post("pref factory");wait_close=pending;
    }else if(page==QUICK&&adding){
       post("group %c add %c",'A'+edit,"LSX"[focus]);wait_close=pending;
    }
    break;
 default:break;
 }
}
static void menu_adjust(int d){
 if(pending||view.busy||scanning()||resetting)return;
 switch(page){
   case PRESETS:case MENU:menu_focus(d);break;
   case GROUPS:template_change(focus,d);break;
   case RADIO:post("pref %s%c",focus?"id":"ch",d>0?'+':'-');break;
   case SYSTEM:post(focus?(d>0?"pref bright+":"pref bright-"):(d>0?"pref idle":"pref idle-"));break;
   case QUICK:activate(CHOOSE+(focus+d+3)%3,false);break;
   case USB:focus=(focus+d+3)%3;paint();break;
   default:break;
 }
}
