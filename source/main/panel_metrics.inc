#if TRACE_ON
static int64_t draw_begin,input_at;
static unsigned area_sum,draw_id;
static int64_t flush_stamp,wait_stamp;
static unsigned flush_us,wait_us,slices;
static int input_kind;
static void perf_input(int kind){
 input_at=now();input_kind=kind;
 TRACE("input",kind,sel,linked,++draw_id);
}
static void perf_display(lv_event_t *e){
 switch(lv_event_get_code(e)){
 case LV_EVENT_RENDER_START:draw_begin=now();area_sum=flush_us=wait_us=slices=0;break;
 case LV_EVENT_FLUSH_START:{
   flush_stamp=now();slices++;
   lv_area_t *a=lv_event_get_param(e);
   if(a)area_sum+=lv_area_get_size(a);
   break;
 }
 case LV_EVENT_FLUSH_FINISH:flush_us+=now()-flush_stamp;break;
 case LV_EVENT_FLUSH_WAIT_START:wait_stamp=now();break;
 case LV_EVENT_FLUSH_WAIT_FINISH:wait_us+=now()-wait_stamp;break;
 case LV_EVENT_REFR_READY:
   if(draw_begin&&area_sum){
     int64_t t=now();
     TRACE("draw",input_at?t-input_at:-1,t-draw_begin,area_sum,input_at?input_kind:0);
     TRACE("parts",slices,flush_us,wait_us,t-draw_begin-flush_us-wait_us);
     input_at=draw_begin=0;
   }break;
 default:break;
 }
}
#else
static void perf_input(int kind){(void)kind;}
#endif
#if BENCH_INPUT && TRACE_ON
// Diagnostic builds only. Inject GPIO states into the unmodified key machine;
// never synthesize a power-button event. Touch IDs drive the actual actions.
static void bench_input(unsigned *keys_in){
 static int64_t until;static int fake;
 int a=__atomic_exchange_n(&bp_action,0,__ATOMIC_ACQ_REL);
 if(a){
   TRACE("bench",a,view.cfg.active,view.cfg.live.on,view.rev);
   if(a==1){wake();show(HOME);sel=member(view.cfg.active);paint();}
   else if(a==2||a==3||a==4||a==5){
     wake();fake=a==3?1:2;
     until=now()+(a==4?10000000:a==5?2920000:3260000);
   }else if(a==6){until=0;}
   else if(a==7){wake();activate(LINK,false);}
   else if(a==8){wake();activate(PRESET_KEY,false);}
   else if(a==9){wake();activate(CLOSE,false);}
   else if(a==10||a==11){wake();activate(a==10?PLUS:MINUS,false);}
   else if(a==12){wake();activate(MUTE+sel,false);}
   else if(a==13){wake();activate(SOLO,false);}
   else if(a==14){wake();activate(HSS,false);}
   else if(a==15){wake();activate(SYNC,false);}
   else if(a>=16&&a<=19&&page==PRESETS){wake();activate(SLOT+a-16,false);}
   else if(a==20){wake();fake=2;until=now()+3110000;}
 }
 if(fake&&now()>=until)fake=0;
 if(fake)*keys_in=fake;
}
#endif
