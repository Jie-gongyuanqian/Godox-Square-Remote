#if TRACE_ON
typedef struct {int64_t time;const char *tag;int a,b,c,d;} PerfEvent;
TaskHandle_t perf_ui,perf_io,perf_rf,perf_owner,perf_dsp;
volatile int perf_holding,perf_nvs_hold,perf_merge;
static TaskHandle_t perf_logger;
static QueueHandle_t samples;
static unsigned missed;
void perf_event(const char *tag,int a,int b,int c,int d){
 if(!samples)return;
 PerfEvent e={esp_timer_get_time(),tag,a,b,c,d};
 if(xQueueSend(samples,&e,0)!=pdTRUE)__atomic_fetch_add(&missed,1,__ATOMIC_RELAXED);
}
static int water(TaskHandle_t h){return h?(int)uxTaskGetStackHighWaterMark(h):-1;}
void perf_memory(void){
 TRACE("heap",heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
   heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
   heap_caps_get_free_size(MALLOC_CAP_SPIRAM),heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 TRACE("stack",water(perf_ui),water(perf_io),water(perf_rf),water(perf_owner));
 TRACE("diag",water(perf_dsp),water(perf_logger),missed,perf_nvs_hold);
 TRACE("merge",perf_merge,perf_holding,0,0);
}
static void output_events(void *arg){
 PerfEvent e;char out[118];
 while(1)if(xQueueReceive(samples,&e,portMAX_DELAY)){
   int n=snprintf(out,sizeof out,"\n@P %lld %s %d %d %d %d\n",(long long)e.time,e.tag,e.a,e.b,e.c,e.d);
   if(n>0&&n<sizeof out&&usb_serial_jtag_is_connected()&&
     usb_serial_jtag_write_bytes(out,n,pdMS_TO_TICKS(5))!=n)__atomic_fetch_add(&missed,1,__ATOMIC_RELAXED);
 }
}
static void perf_start(void){
 perf_owner=xTaskGetCurrentTaskHandle();
 samples=xQueueCreate(64,sizeof(PerfEvent));
 if(samples)xTaskCreatePinnedToCore(output_events,"metrics",3072,NULL,2,&perf_logger,0);
}
#if BENCH_INPUT
volatile int bp_action,bp_delay;
static bool bench_line(const char *line){
 if(strncmp(line,"@BP ",4))return false;
 View v={0};v24_get(&v);
 if(!v.cfg.usb||v.cfg.ch!=10||v.cfg.id!=7||v.locked)return true;
 int action=atoi(line+4);
 if(!action)perf_memory();
 else if(action>=100&&action<=3000)bp_delay=action==100?0:action;
 else if(action>0&&action<100)__atomic_store_n(&bp_action,action,__ATOMIC_RELEASE);
 return true;
}
#endif
#endif
