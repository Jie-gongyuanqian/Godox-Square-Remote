#include "panel.h"
#include "v24.h"
#include "perf.h"
#include "survey.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>
#ifndef STUDIO_SIM
#include "bsp/esp-bsp.h"
#include "bsp/display.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_timer.h"
#endif
#include <stdarg.h>
#include <stdlib.h>
#include "cn17.inc"
#include "cn20.inc"
#include "cn26.inc"
#ifndef STUDIO_SIM
#include "driver/usb_serial_jtag.h"
#endif
// Match the earlier square controller's AMOLED palette before RGB565 conversion.
#define INK 0x08090B
#define PANEL 0x191B20
#define LIFT 0x292D32
#define EDGE 0x34383F
#define SOFT 0xACB3BE
#define FG 0xF9FAFC
#define HOT 0xFF881D
#define GREEN 0x9AE98D
#define PALE HOT
#define OFFTEXT 0x9CA5AC
#define MID LV_TEXT_ALIGN_CENTER
#define LEFT LV_TEXT_ALIGN_LEFT
#define RIGHT LV_TEXT_ALIGN_RIGHT
#define M16 (&lv_font_montserrat_16)
#define M20 (&lv_font_montserrat_20)
#define M26 (&lv_font_montserrat_26)
#define M36 (&lv_font_montserrat_36)
#define M48 (&lv_font_montserrat_48)
#define CN (&cn17)
#define CNM (&cn20)
#define CNL (&cn26)
enum Page { HOME, MENU, GROUPS, RADIO, USB, SYSTEM, QUICK, PRESETS };
enum HitId {
 NONE=0,HEADER,STEP,HSS,SYNC,ADD,HAMBURGER,MINUS,PLUS,LINK,LOCK,BACK,CLOSE,
 CHDEC,CHINC,IDDEC,IDINC,CHFOCUS,IDFOCUS,USBSW,IDLE,BRIGHT,RESET,OK,CANCEL,
 REMOVE,ROLE,UNLOCK,SCAN,SOLO,PRESET_KEY,
 CARD=40,MUTE=44,SLOT=48,TILE=52,SELECT=56,TYPE=60,TAG=64,SWITCH=68,
 CHOOSE=72,LOGROW=76
};
typedef struct {int16_t x,y,w,h,id;} Hit;
static Hit targets[48];
static int ntarget,sel,linked,asleep,survey_running,focus,edit;
static bool pending,usb_live,touching,resetting,adding;
static enum Page page=HOME,origin=HOME;
static View view;
static lv_obj_t *root;
static char notice[72];
static unsigned notice_color;
static int64_t wake_until,notice_until,last_activity,reset_until,host_until,pwr_guard;
static int64_t now(void){return esp_timer_get_time();}
static int member(unsigned mask){
 for(int i=0;i<NGR;i++)if(mask&(1u<<i))return i;
 return 0;
}
static bool active(int g){return g>=0&&g<NGR&&(view.cfg.active&(1u<<g));}
static Levels output_levels(void){return view.solo?view.audition:view.cfg.live;}
static int effective_step(int g){
 const Profile *c=&view.cfg;
 if(c->step!=1)return c->step;
 return ext(c,g)||(linked&&(c->x&c->live.on&c->active))?3:1;
}
static const char *role_name(int g){
 const char *roles[]={"无","主灯","辅灯","轮廓","背景"};
 return roles[view.cfg.role[g]];
}
static const char *low_text(int g){
 return profile_code(&view.cfg,g)=='X'?"1/1024":profile_code(&view.cfg,g)=='L'?"1/128":"1/256";
}
#include "damage.inc"
static void paint(void){
 if(view.solo)sel=member(view.solo);
 if(!active(sel))sel=member(view.cfg.active);
 if(!view.cfg.live.on||view.locked||view.solo)linked=0;
 if(linked&&!(view.cfg.live.on&(1u<<sel)))sel=member(view.cfg.live.on);
 if(root)invalidate_updates();
}
static void note(const char *s,unsigned color){
 snprintf(notice,sizeof notice,"%s",s);notice_color=color;
 notice_until=now()+2000000;paint();
}
static bool wake(void){
 last_activity=now();
 if(asleep){
    asleep=0;wake_until=now()+750000;
#ifndef STUDIO_SIM
    const int b[]={24,56,90};bsp_display_brightness_set(b[view.cfg.brightness]);
#endif
    paint();return true;
 }
 return now()<wake_until;
}
static void perf_input(int kind);
static void post(const char *fmt,...){
 if(pending||view.busy)return;
 char s[48];va_list ap;va_start(ap,fmt);int n=vsnprintf(s,sizeof s,fmt,ap);va_end(ap);
 if(n<=0||n>=(int)sizeof s)return;
 if(!strncmp(s,"fast ",5))perf_input(1);
 else if(!strncmp(s,"set ",4))perf_input(2);
 else if(!strncmp(s,"mode ",5)||!strncmp(s,"solo ",5)||!strncmp(s,"hss ",4))perf_input(3);
 pending=v24_local(s);if(!pending)note("忙，请稍后",PALE);
}
static void change(int plus){
 if(view.locked||view.busy||pending||scanning())return;
 if(linked)post("set link %c",plus?'+':'-');
 else post("set %c - %c",'A'+sel,plus?'+':'-');
}
#include "display.inc"
#include "actions.inc"
#include "panel_metrics.inc"
#include "keys.inc"
#include "touch.inc"
#ifndef STUDIO_SIM
#include "board.inc"
#endif
