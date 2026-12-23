// Only the command coordinator calls this translation unit. Use the real
// reducer on a private value, never peripherals, global scan state or NVS.
// The RF owner revalidates every ordered command against its committed state.
#include "v24.h"
static View st;
static bool remote_cmd,dirty;
static int64_t last_test;
static bool scanning(void){return false;}
static bool scan_start(void){return false;}
static int64_t esp_timer_get_time(void){return 5000000;}
static void pause_ms(int ms){(void)ms;}
static bool emit_frame(tx_frame_t f){return f.kind==0xa9;}
static const char *persist(Profile c){st.cfg=c;return NULL;}
static void save_lock(bool lock){st.locked=lock;}
#include "dispatch.inc"
const char *v24_project(View *next,const char *cmd,bool usb){
 st=*next;remote_cmd=usb;dirty=false;
 if(!strncmp(cmd,"test ",5)||!strcmp(cmd,"scan"))return NULL;
 const char *err=dispatch(cmd);
 if(!err)*next=st;
 return err;
}
