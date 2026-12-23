static lv_point_t start;
static int initial_hit;
static bool moved;
static void screen_event(lv_event_t *e){
 lv_event_code_t code=lv_event_get_code(e);
 if(code==LV_EVENT_DRAW_MAIN){render(lv_event_get_layer(e));return;}
 if(code==LV_EVENT_PRESS_LOST){touching=false;return;}
 if(code!=LV_EVENT_PRESSED&&code!=LV_EVENT_PRESSING&&code!=LV_EVENT_RELEASED&&code!=LV_EVENT_LONG_PRESSED)return;
 lv_indev_t *dev=lv_indev_active();if(!dev)return;
 lv_point_t pt;lv_indev_get_point(dev,&pt);
 if(code==LV_EVENT_PRESSED){
   touching=!wake()&&!pending&&!view.busy&&!key_active();
   if(touching){start=pt;render(NULL);initial_hit=target(pt.x,pt.y);moved=false;}
   return;
 }
 if(!touching)return;
 int dy=pt.y-start.y,dx=pt.x-start.x;
 if(abs(dy)>24||abs(dx)>24)moved=true;
 if(page==HOME&&!view.locked&&start.y<65&&dy>58&&abs(dx)<100&&!pending&&!view.busy){
   touching=false;show(MENU);return;
 }
 if(code==LV_EVENT_PRESSING)return;
 touching=false;last_activity=now();
 if(!moved&&initial_hit==target(pt.x,pt.y))activate(initial_hit,code==LV_EVENT_LONG_PRESSED);
}
static void build_ui(void){
 root=lv_screen_active();
 lv_obj_remove_style_all(root);
 lv_obj_set_scrollable(root,false);lv_obj_set_clickable(root,true);
 lv_obj_set_style_bg_color(root,lv_color_hex(INK),0);lv_obj_set_style_bg_opa(root,LV_OPA_COVER,0);
 lv_obj_add_event_cb(root,screen_event,LV_EVENT_ALL,NULL);paint();
}
static void refresh(void){
 View v;if(!v24_get(&v))return;
 bool changed=v.rev!=view.rev;
 bool ack=v.ack!=view.ack;
 bool redraw=changed||v.battery!=view.battery||(page==SYSTEM&&v.mv/10!=view.mv/10);
 if(v.log_rev!=view.log_rev){
    host_until=now()+15000000;
    if(page==USB)redraw=true;
 }
 if(host_until&&now()>=host_until){host_until=0;if(page==USB)redraw=true;}
 bool solo_change=view.solo!=v.solo;
 view=v;
 if(changed){
   pending=false;touching=false;
   const char *s=view.event;
   bool ok=!strcmp(s,"AIM")||!strcmp(s,"SYNC")||!strcmp(s,"SENT")||!strcmp(s,"SAVED")||!strcmp(s,"FAST");
   if(held&&strcmp(s,"FAST")&&strcmp(s,"SAVED"))stop_repeat=1;
   if(wait_close&&ok){
      if(page==QUICK&&adding)sel=edit;
      show(page==QUICK?origin:HOME);
   }
   wait_close=false;
   if(page==QUICK&&!adding)focus=profile_index(edit);
   if(page==QUICK&&adding==active(edit))show(HOME);
   if(view.locked)show(HOME);
   if(!strcmp(s,"SYNC"))note("同步已发，请核对灯屏",GREEN);
   else if(!strcmp(s,"SOLO_ACTIVE"))note("请先退出 SOLO",PALE);
   else if(ok&&solo_change&&view.solo)note("仅当前组独亮，再点 SOLO 恢复",HOT);
   else if(ok&&solo_change&&!view.solo)notice_until=0;
   else if(!strcmp(s,"FAST"))note("快调  1 EV",PALE);
   else if(!strcmp(s,"HSS_LIMIT"))note("HSS 下限  1/16",PALE);
   else if(!strcmp(s,"HSS_PROFILE"))note("请先关闭 HSS",PALE);
   else if(!strcmp(s,"SENT"))note("已发，请核对灯屏",FG);
   else if(!strcmp(s,"SAVED")&&page==PRESETS)note("已保存当前布光",GREEN);
   else if(!strcmp(s,"SAVED"))note("已保存",FG);
   else if(!strcmp(s,"LIMIT"))note("已到极限",PALE);
   else if(!strcmp(s,"OFF"))note("请先开启灯组",PALE);
   else if(!strcmp(s,"COOLDOWN"))note("试闪需间隔 4 秒",PALE);
   else if(!strcmp(s,"PROFILE_CONFLICT"))note("当前功率或预设超出模板",PALE);
   else if(!strcmp(s,"LAST_GROUP"))note("至少保留一组",PALE);
   else if(!strcmp(s,"USB_LOCKED"))note("串口控制已锁定",PALE);
   else if(*s&&strcmp(s,"AIM"))note("未完成，请核对灯屏",PALE);
   last_activity=now();
 }
 if(ack){
   if(view.result==1)note("同步已发，请核对灯屏",GREEN);
   if(view.result==2)note("已保存当前布光",GREEN);
 }
 if(resetting&&now()>=reset_until){resetting=false;redraw=true;}
 if(notice_until&&now()>=notice_until){notice_until=0;redraw=true;}
 if(survey_running&&progress()<0){
    char s[72];int n=0;
    for(int i=0;i<3;i++)if(survey.top[i])n+=snprintf(s+n,sizeof s-n," CH%02d %d/4",survey.top[i],survey.hits[i]);
    note(n?s:"无推荐，请重扫",PALE);notice_until=now()+10000000;survey_running=0;redraw=true;
 }
 if(redraw)paint();
}
