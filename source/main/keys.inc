// Physical + / - commit a fine step on release. No fine prefix before a coarse hold.
enum {HOLD_US=450000,REPEAT_US=300000};
static int menu_key,held,discard,fast_seen,finish,stop_repeat;
static char held_target;
static int64_t down_at,next_repeat,block;
static bool key_active(void){return held||finish||menu_key;}
static void keys(int buttons,int irq){
 const int64_t t=now();
 bool woke=(buttons||irq)&&wake();
 if(woke||asleep){held=finish=menu_key=0;discard=buttons!=0;block=t+750000;return;}
 if(discard){if(!buttons)discard=false;return;}
 if(t<block){if(buttons)discard=true;return;}
 if(touching){
   if(buttons)discard=true;
   return;
 }
 if(page!=HOME&&!view.locked){
   if(irq&12){
      block=t+850000;menu_key=0;discard=buttons!=0;wait_close=false;show(HOME);return;
   }
   if(buttons==3){menu_key=0;discard=1;return;}
   if(menu_key){
     if(buttons!=menu_key){
       if(!buttons&&t-down_at>=18000&&!fast_seen)menu_adjust(menu_key==2?1:-1);
       menu_key=0;if(buttons)discard=1;
     }else if(t>=next_repeat){
       if((page==MENU||page==PRESETS)&&!fast_seen){
         if(page==PRESETS)activate(SLOT+focus,false);else open_tile(focus);
         discard=1;menu_key=0;return;}
       if(page==RADIO){menu_adjust(menu_key==2?1:-1);fast_seen=1;next_repeat=t+200000;}
     }
   }else if(buttons){
      menu_key=buttons;down_at=t;next_repeat=t+550000;fast_seen=0;
   }
   return;
 }
 if(!held&&!finish&&!pending&&!view.busy&&(irq&4)){
   block=t+850000;post("lock");return;
 }
 if(view.locked||scanning()){
   if(buttons)discard=true;
   held=finish=0;return;
 }
 if(held&&buttons!=held){
   int previous=held;held=0;
   if(buttons)discard=true;
   if(fast_seen)finish=1;
   else if(!buttons&&t-down_at>=18000&&!pending&&!view.busy)change(previous==2);
 }
 if(finish){
   if(!pending&&!view.busy){
     char s[12];snprintf(s,sizeof s,"end %c",held_target);post(s);
     if(pending)finish=0;
   }
   if(buttons)discard=true;
   return;
 }
 if(!held&&(pending||view.busy)){if(buttons)discard=true;return;}
 if(held){
   if(t>=next_repeat&&!stop_repeat&&!pending&&!view.busy){
     char s[12];snprintf(s,sizeof s,"fast %c %c",held_target,held==2?'+':'-');
     post(s);
     if(pending){fast_seen=1;next_repeat+=REPEAT_US;
        if(next_repeat<=t)next_repeat=t+REPEAT_US;}
   }
   return;
 }
 if((irq&8)&&!buttons&&t>=pwr_guard){
   if(!(output_levels().on&(1<<sel))){note("选中组已关",PALE);return;}
   char cmd[12];snprintf(cmd,sizeof cmd,"test %c",'A'+sel);
   block=t+700000;post(cmd);return;
 }
 if(buttons==3){discard=1;return;}
 if(buttons){
    held=buttons;down_at=t;next_repeat=t+HOLD_US;fast_seen=stop_repeat=0;
    held_target=linked?'*':'A'+sel;
 }
}
