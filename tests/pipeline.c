// Deterministically interleave a physical trial with host requests. No hardware.
#include <assert.h>
#include "v24.h"
typedef int TaskHandle_t;
typedef unsigned TickType_t;
#define portENTER_CRITICAL(x) ((void)0)
#define portEXIT_CRITICAL(x) ((void)0)
#define pdMS_TO_TICKS(n) (n)
#define xTaskNotifyGive(t) ((void)(t))
#define TRACE_ON 0
#define BENCH_INPUT 0
static View st,published;
static bool remote_cmd,dirty;
static int last_test=-5000000,frame,flashes,rejected;
static int64_t timer=5000000;
static int64_t esp_timer_get_time(void){return timer;}
static bool scanning(void){return false;}
static bool scan_start(void){return false;}
static void pause_ms(int n){timer+=n*1000;}
static void save_lock(bool x){st.locked=x;}
static const char *persist(Profile p){st.cfg=p;return NULL;}
static bool emit_frame(tx_frame_t f){
 if(f.kind==0xd5){assert(f.payload==9);flashes++;}
 else assert(f.kind==0xa9);
 frame++;return true;
}
static void reject(long seq,const char *s){assert(seq==4&&!strcmp(s,"BUSY"));rejected++;}
#include "dispatch.inc"
#include "pipeline.inc"
static void submit(long n,const char *s){io_submit(n,s,timer);}
static void check_next(const char *expected){
 Job j;TickType_t wait=0;
 assert(pop_job(&j,&wait));
 const char *cmd=j.large?bulk:j.cmd;
 assert(!strcmp(cmd,expected)&&!j.kind);
 frame=0;remote_cmd=j.seq>0;
 assert(j.generation==generation);
 const char *err=dispatch(cmd);assert(!err);
 complete(&j,cmd,err);
}
int main(void){
 rf_task=1;st.cfg=factory;st.cfg.x=1;st.cfg.basic=0;st.cfg.active=st.cfg.live.on=15;st.cfg.n=4;
 published=st;
 submit(-1,"set link +");
 Job j;TickType_t wait=0;assert(pop_job(&j,&wait));
 assert(j.mask==15&&j.kind==FINE&&j.target.p[0]==57&&j.target.p[3]==57);
 // Freeze the new target while the worker simulates the trial.
 st.cfg.live=j.target;complete(&j,j.cmd,NULL);
 submit(-1,"test A");
 assert(published.busy);
 submit(1,"state");submit(2,"set B - 1/32");submit(3,"sync");submit(4,"test B");
 assert(rejected==1&&flashes==0);
 check_next("test A");assert(flashes==1&&published.busy);
 check_next("state");assert(st.cfg.live.on==15);
 check_next("set B - 1/32");check_next("sync");
 assert(!published.busy&&!queue.count&&flashes==1&&st.cfg.live.p[1]==50);
 assert(!memcmp(&published.cfg,&st.cfg,sizeof st.cfg));
 submit(-1,"fast A -");submit(-1,"fast A -");submit(-1,"end A");
 submit(-1,"hss on");submit(-1,"hss off");
 assert(queue.count==3&&pop_job(&j,&wait)&&j.kind==FINAL&&j.target.p[0]==77);
 assert(!superseded(&j));st.cfg.live=j.target;complete(&j,j.cmd,NULL);
 check_next("hss on");assert(st.cfg.pre_hss_power[0]==77);
 check_next("hss off");assert(st.cfg.live.p[0]==77);
 v24_hold(true);assert(holding());v24_hold(false);assert(just_released());
 timer+=SAVE_AFTER_US;assert(!just_released());
 submit(-1,"mode A OFF");submit(-1,"test B");
 assert(pop_job(&j,&wait));complete(&j,j.cmd,"TX_FAILED");
 assert(pop_job(&j,&wait)&&j.generation!=generation);
 assert(!published.busy&&published.cfg.live.on==15&&flashes==1);
 puts("PASS simulated ALL / PWR / USB / SYNC interleaving, HSS release, deferral and failed generation cancellation");
}
