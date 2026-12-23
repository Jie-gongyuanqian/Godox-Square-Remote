#include "v24.h"
#include "perf.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "tx_cmd.h"
#include "survey.h"
#include "solo.h"
#if !HEADLESS_USB_ONLY
#include "panel.h"
#endif
#include "multi_frames.h"
#include "tx_frame.h"
#include "uart_mirror.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "driver/uart.h"
#ifndef SR_TX_ENABLE
#define SR_TX_ENABLE 0
#endif
#ifndef SR_STEP6O
#define SR_STEP6O 0
#endif
#if SR_TX_ENABLE && !SR_STEP6O
#error "SR_TX_ENABLE=1 needs the step6o RF backend port (SR_STEP6O=1)"
#endif
#if SR_TX_ENABLE
#include "txv1/tx_core.h"
#include "tx_rf_s3.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_rom_crc.h"
#if HEADLESS_USB_ONLY
#if CONFIG_SPIRAM || !CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG || !CONFIG_ESPTOOLPY_FLASHSIZE_4MB || !CONFIG_IDF_TARGET_ESP32S3
#error "The USB stick needs ESP32-S3, 4 MB flash, USB Serial/JTAG CDC and no PSRAM"
#endif
// Reserve at link time so a fragmented heap cannot break the first command.
static uint32_t wave[TX_MAX_SAMPLES] __attribute__((aligned(16)));
#else
static uint32_t *wave;   /* PSRAM, allocated on first armed fire (internal RAM is needed by the RX path) */
#endif
static volatile int pend, done, wave_n, wave_phy, wave_backoff, fire_rc;
static sr_tx_report_t rep;
static int n_fired;
static int64_t previous_stop,not_before;
// RF owner only. Preparation can occupy the quiet interval. The radio
// handoff itself remains gated by the absolute deadline after the last stop.
static void await_gap(int64_t deadline){
 for(;;){
   int64_t us=deadline-esp_timer_get_time();
   if(us<=0)return;
   vTaskDelay(pdMS_TO_TICKS(us/1000)+1);
 }
}
enum { MAX_RECEIPT=32 };
/* Successful radio playbacks, not lamp confirmations. D5 is zero-extended. */
static char receipt[8*MAX_RECEIPT+1];
int tx_cmd_poll_fire(void) {
    if (!__atomic_load_n(&pend, __ATOMIC_ACQUIRE)) return 0;
    fire_rc = sr_tx_fire(wave, wave_n, wave_phy, wave_backoff, &rep);
    __atomic_store_n(&pend, 0, __ATOMIC_RELEASE); __atomic_store_n(&done, 1, __ATOMIC_RELEASE);
    return 1;
}
#endif
#define printf um_printf
#include "metrics.inc"
/* The stdout VFS may drop a complete line when its SOF monitor misses ticks
 * during RF playback. Queue a protocol line as a single bounded write; a
 * fresh newline also isolates it from any cut-off diagnostics. No RF retries. */
static void usb_line(long seq,const char *line,int n,size_t cap){
    if(n<=0||(size_t)n>=cap||!usb_serial_jtag_is_driver_installed())return;
    // Ignore brief missed USB SOF ticks immediately following RF activity.
    static int64_t last_usb;
    if(usb_serial_jtag_is_connected()||seq>=0)last_usb=esp_timer_get_time();
    if(seq<0&&(!last_usb||esp_timer_get_time()-last_usb>800000))return;
    usb_serial_jtag_write_bytes(line,(size_t)n,seq>0?pdMS_TO_TICKS(25):0);
}
/* executor send(): tx_rf + tx_wave + one-shot playback; returns "" on success or an error code */
static const char *fire_one(long seq, int ch, int id, tx_frame_t f, int idx) {
    tx_rf_t r; char fhex[40];
    if (tx_rf(ch, 0, &r) || tx_hex(id, f, fhex, sizeof fhex) < 0) return "BAD_FRAME";
#if !HEADLESS_USB_ONLY
    if (!wave) wave = heap_caps_malloc(TX_MAX_SAMPLES * 4, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!wave) return "NO_MEM";
#endif
    int n = tx_wave(id, f, r.offset_hz, wave, TX_MAX_SAMPLES);
    if (n <= 0) return "WAVE";
    wave_n = n; wave_phy = r.phy; wave_backoff = 60; done = 0;   /* tx_defaults backoff */
    if(!idx&&previous_stop&&not_before<previous_stop+GROUP_GAP*1000)
        not_before=previous_stop+GROUP_GAP*1000;
    await_gap(not_before);
    not_before=0;
    if(seq>=0) n_fired++;
    __atomic_store_n(&pend, 1, __ATOMIC_RELEASE);
    int64_t w0 = esp_timer_get_time();
    while (!__atomic_load_n(&done, __ATOMIC_ACQUIRE) && esp_timer_get_time() - w0 < 3000000) vTaskDelay(1);
    if (!done) { __atomic_store_n(&pend, 0, __ATOMIC_RELEASE); return "FIRE_TIMEOUT"; }
    int64_t gap=idx?rep.play_us-previous_stop:0;
    previous_stop=rep.stop_enter_us;
    char detail[180];
    int len=snprintf(detail,sizeof detail,"\n@TXRF {\"seq\":%ld,\"idx\":%d,\"n_fired\":%d,\"ch\":%d,\"id\":%d,\"hex\":\"%s\",\"gap_us\":%lld,\"rc\":%d}\n",
           seq,idx,n_fired,ch,id,fhex,(long long)gap,fire_rc);
    usb_line(seq,detail,len,sizeof detail);
    return fire_rc ? "RF_STOP_FAIL" : "";
}
static View st, published;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static nvs_handle_t store;
static QueueHandle_t inbox;
typedef struct {char cmd[48];int64_t queued;} Request;
static int batt=-1,voltage=-1,frame;
static long transaction;
static bool remote_cmd,dirty;
static int64_t last_test=-5000000;
static bool query_cmd(const char *cmd);
static void reject(long seq,const char *err);
#include "pipeline.inc"
static void pause_ms(int ms){
 if(ms==MODE_GAP||ms==GROUP_GAP||ms==HSS_GAP||ms==REPEAT_GAP){
    not_before=previous_stop+(int64_t)ms*1000;
 }else vTaskDelay(pdMS_TO_TICKS(ms)+1); // actual pre/post trigger guards
}
static void publish(void){
 st.mv=__atomic_load_n(&voltage,__ATOMIC_RELAXED);
 st.battery=__atomic_load_n(&batt,__ATOMIC_RELAXED);
 portENTER_CRITICAL(&mux);published=st;portEXIT_CRITICAL(&mux);
}
void v24_battery(int pc,int mv){__atomic_store_n(&voltage,mv,__ATOMIC_RELAXED);__atomic_store_n(&batt,pc,__ATOMIC_RELAXED);}
bool v24_get(View *out){
 portENTER_CRITICAL(&mux);*out=published;portEXIT_CRITICAL(&mux);
 out->mv=__atomic_load_n(&voltage,__ATOMIC_RELAXED);
 out->battery=__atomic_load_n(&batt,__ATOMIC_RELAXED);
 return out->rev!=0;
}
bool v24_local(const char *cmd){
 Request r={0};View v;
 if(!inbox||!v24_get(&v)||v.busy||strlen(cmd)>=sizeof(r.cmd))return false;
 strcpy(r.cmd,cmd);r.queued=esp_timer_get_time();
 return xQueueSend(inbox,&r,0)==pdTRUE;
}
static bool emit_frame(tx_frame_t f){
 if(frame>=MAX_RECEIPT||f.payload>0xffffffu)return false;
 if(f.kind==0xd5&&(f.payload!=9||st.locked))return false;
 const char *err=fire_one(transaction,st.cfg.ch,st.cfg.id,f,frame++);
 if(*err)printf("@ERR v24 %s\n",err);
 if(*err)return false;
 snprintf(receipt+(frame-1)*8,9,"%08X",((unsigned)f.kind<<24)|(unsigned)f.payload);
 return true;
}
static const char *persist(Profile c){
 if(!valid_profile(&c))return "INVALID_CONFIG";
 if(!dirty&&!memcmp(&st.cfg,&c,sizeof c))return NULL;
 if(defer_save||holding()){
    st.cfg=c;dirty=true;save_after=esp_timer_get_time()+SAVE_AFTER_US;
    return NULL;
 }
 if(!store||nvs_set_blob(store,"cfg",&c,sizeof c)!=ESP_OK||nvs_commit(store)!=ESP_OK)return "NVS";
#if TRACE_ON
 if(perf_holding)perf_nvs_hold++;
 TRACE("nvs",perf_holding,c.active,c.live.on,0);
#endif
 st.cfg=c;dirty=false;return NULL;
}
static void save_lock(bool locked){
 st.locked=locked;
 if(!store||nvs_set_u8(store,"lock",locked)!=ESP_OK||nvs_commit(store)!=ESP_OK)st.locked=true;
}
static void migrate_nvs(void){
 const char *names[]={"pad23","pad22","pad21"};
 const size_t sizes[]={V23_BYTES,V22_BYTES,V21_BYTES};
 for(int i=0;i<3;i++){
   nvs_handle_t old;
   esp_err_t rc=nvs_open(names[i],NVS_READONLY,&old);
   if(rc==ESP_ERR_NVS_NOT_FOUND)continue;
   if(rc!=ESP_OK){save_lock(true);return;}
   Profile prev; Legacy old_cfg={0};
   size_t bytes=sizes[i];
   size_t used=bytes;
   rc=nvs_get_blob(old,"cfg",&old_cfg,&used);
   uint8_t locked=0;
   if(nvs_get_u8(old,"lock",&locked)==ESP_OK&&locked)save_lock(true);
   nvs_close(old);
   if(rc==ESP_ERR_NVS_NOT_FOUND)continue;
   if(rc!=ESP_OK||used!=bytes||!from_legacy(&old_cfg,used,&prev)||!valid_profile(&prev)){save_lock(true);return;}
   dirty=true;
   if(persist(prev))save_lock(true);
   else printf("@MIGRATED %s -> pad24\n",names[i]);
   return;
 }
}
void v24_start(void){
 st.cfg=factory;st.rev=1;
 if(nvs_flash_init()==ESP_OK&&nvs_open("pad24",NVS_READWRITE,&store)==ESP_OK){
   size_t n=sizeof(Profile);Profile c={0};uint8_t lock=0;
   esp_err_t rc=nvs_get_blob(store,"cfg",&c,&n);
   if(rc==ESP_OK&&n==sizeof c&&valid_profile(&c))st.cfg=c;
   else if(rc==ESP_ERR_NVS_NOT_FOUND){
      migrate_nvs();
#if HEADLESS_USB_ONLY
      if(!st.locked){dirty=true;if(persist(st.cfg))st.locked=true;}
#endif
   }
   else st.locked=true;
   if(nvs_get_u8(store,"lock",&lock)==ESP_OK&&lock)st.locked=true;
 }else st.locked=true;
 inbox=xQueueCreate(16,sizeof(Request));publish();
 printf("@V24BOOT storage=%d locked=%d active=%d\n",!!store,st.locked,st.cfg.active);
}
#include "dispatch.inc"
static unsigned line_crc(const char *s){
 return (unsigned)esp_rom_crc32_le(0,(const uint8_t*)s,strlen(s));
}
static void reply(long seq,const char *err,int frames){
 char json[CFG_SIZE],body[CFG_SIZE+220+sizeof receipt];
 if(!st.cfg.usb&&seq<0)return;
 if((err&&!st.cfg.usb)||(err&&!strcmp(err,"USB_LOCKED")))strcpy(json,"null");
 else dump_cfg(&st.cfg,json);
 Profile output=st.cfg.usb?operating(&st):(Profile){0};
 int n=snprintf(body,sizeof body,"{\"seq\":%ld,\"ok\":%d,\"err\":\"%s\",\"frames\":%d,\"tx\":\"%s\",\"sent\":%u,\"locked\":%d,\"battery\":%d,\"mv\":%d,\"solo\":%u,\"output\":" LEVEL_FMT ",\"cfg\":%s}",
            seq,!err,err?err:"",frames,frames&&!err?receipt:"",st.sent,st.locked,st.battery,st.mv,st.cfg.usb?(unsigned)st.solo:0u,LVARGS(output.live),json);
 if(n<2||n>=(int)sizeof body)return;
 unsigned crc=line_crc(body);
 body[n-1]=0;
 char line[sizeof body+40];
 int len=snprintf(line,sizeof line,"\n@V24R %s,\"crc\":\"%08x\"}\n",body,crc);
 usb_line(seq,line,len,sizeof line);
}
static void reject(long seq,const char *err){
 char body[220],line[256];
 snprintf(body,sizeof body,"{\"seq\":%ld,\"ok\":0,\"err\":\"%s\",\"frames\":0,\"tx\":\"\",\"cfg\":null}",seq,err);
 unsigned crc=line_crc(body);body[strlen(body)-1]=0;
 int n=snprintf(line,sizeof line,"\n@V24R %s,\"crc\":\"%08x\"}\n",body,crc);usb_line(seq,line,n,sizeof line);
}
// A snapshot contains absolute positions. Replaying +/- here would lose
// coalesced steps. Do not modify pre-HSS, scene data or the normal SOLO image.
static const char *send_power(const Job *j){
 Profile c=operating(&st);
 if(st.locked||scanning()||!j->mask||(j->mask&~c.live.on)||
    c.live.on!=j->target.on)return "STALE";
 for(int g=0;g<NGR;g++)if(j->mask&(1<<g))c.live.p[g]=j->target.p[g];
 if(!valid_profile(&c))return "RANGE";
 if(j->kind==FINE)return st.solo?send_audition(c,j->mask,false,false):apply(c,j->mask,false,false);
 st.sent&=~j->mask;
 bool first=true,ok=true;
 for(int g=0;g<NGR;g++)if(j->mask&(1<<g)){
    if(!first){
      pause_ms(GROUP_GAP);
      if(j->kind==FAST&&!c.hss&&ok){
         // Give release the whole inter-group quiet interval to supersede
         // the outgoing draft. Never interrupt a mode/power pair.
         await_gap(not_before);
         if(superseded(j))return NULL;
      }
    }
    first=false;
    if(!one_group(&c,g,true,false,emit_frame,pause_ms))ok=false;
 }
 if(c.hss){pause_ms(GROUP_GAP);if(!b3(true,emit_frame))ok=false;}
 if(!ok)return "TX_FAILED";
 if(st.solo)st.audition=c.live;
 else if(memcmp(&st.cfg,&c,sizeof c)){st.cfg=c;dirty=true;}
 st.sent|=j->mask;
 return NULL;
}
static void execute_job(Job *j){
 const char *cmd=j->large?bulk:j->cmd;
 transaction=j->seq;remote_cmd=j->seq>0;frame=0;receipt[0]=0;
 // USB writes normally remain durable before their sequenced reply.
 defer_save=j->kind!=ORDERED;
 int64_t t=esp_timer_get_time();
 const char *err=j->generation!=generation?"STALE":j->kind?send_power(j):dispatch(cmd);
 if(defer_save&&dirty)save_after=(j->kind==FINAL?j->queued:esp_timer_get_time())+SAVE_AFTER_US;
 defer_save=false;
 TRACE("rf",t-j->queued,esp_timer_get_time()-t,frame,j->kind==FINAL?2:j->kind==FAST?1:0);
 if(j->kind==FINAL)TRACE("tail",esp_timer_get_time()-j->queued,frame,j->mask,err!=NULL);
 (void)t;
 complete(j,cmd,err);
 st.battery=__atomic_load_n(&batt,__ATOMIC_RELAXED);
 st.mv=__atomic_load_n(&voltage,__ATOMIC_RELAXED);
 reply(j->seq,err,frame);
}
static void rf_loop(void *arg){
#if TRACE_ON
 perf_rf=xTaskGetCurrentTaskHandle();
#endif
 for(;;){
    Job j;
    TickType_t sleep=dirty?pdMS_TO_TICKS(20):portMAX_DELAY;
    if(pop_job(&j,&sleep)){execute_job(&j);continue;}
    if(dirty&&save_after&&!holding()&&!just_released()&&esp_timer_get_time()>=save_after){
       save_after=esp_timer_get_time()+SAVE_AFTER_US;
       const char *err=persist(st.cfg);
       if(err){portENTER_CRITICAL(&mux);event_of(&published,err);portEXIT_CRITICAL(&mux);}
    }
    ulTaskNotifyTake(pdTRUE,sleep);
 }
}
static void handle_usb(char *line){
#if BENCH_INPUT && TRACE_ON
 if(bench_line(line))return;
#endif
 static long last=0;
 // Existing Mac panel discovers the version via its read-only handshake.
 if(!strncmp(line,"@TXCMD {\"seq\":",14)){
    char *e;long q=strtol(line+14,&e,10);
    if(q>0&&q<=999999999&&!strcmp(e,",\"op\":\"probe\"}"))
        printf("@TXACK {\"seq\":%ld,\"op\":\"probe\",\"ok\":1,\"err\":\"LINK_ONLY\",\"mode\":0,\"armed\":0,\"rf\":0,\"v\":24}\n",q);
    return;
 }
 if(strncmp(line,"@V24 ",5))return;
 char *end;
 long seq=strtol(line+5,&end,10);
 if(seq<1||seq>999999999||*end!=' ')return;
 // Read-only terminal queries may be typed by hand. Mutations require a complete line.
 char *check=strrchr(end+1,'*');
 if(check&&check[-1]==' '){
    char want[9];check[-1]=0;snprintf(want,sizeof want,"%08x",line_crc(line));
    if(strcmp(check+1,want)){reject(seq,"CRC");return;}
 }else if(!query_cmd(end+1)){reject(seq,"CRC");return;}
 if(seq<=last){reject(seq,"REPLAY");return;}
 last=seq;
 io_submit(seq,end+1,esp_timer_get_time());
}
static void task(void *arg){
#if TRACE_ON
 perf_io=xTaskGetCurrentTaskHandle();
#endif
 static char line[CMD_SIZE];unsigned len=0;bool discard=false;
 int64_t last=0;
 for(;;){
   Request r;
   if(xQueueReceive(inbox,&r,pdMS_TO_TICKS(2))==pdTRUE)io_submit(-1,r.cmd,r.queued);
   uint8_t buf[128];
   int n=usb_serial_jtag_is_driver_installed()?usb_serial_jtag_read_bytes(buf,sizeof buf,0):0;
   for(int i=0;i<n;i++){
     uint8_t ch=buf[i];
     int64_t now=esp_timer_get_time();if(len&&now-last>2000000)discard=true;last=now;
     if(ch=='\n'){
        if(!discard&&len){line[len]=0;handle_usb(line);}
        discard=false;len=0;
     }else if(ch<32||ch>126||len>=sizeof(line)-1)discard=true;
     else line[len++]=ch;
   }
 }
}
void tx_cmd_start(void){
 usb_serial_jtag_driver_config_t buffers={.tx_buffer_size=4096,.rx_buffer_size=1024};
 if(usb_serial_jtag_driver_install(&buffers)==ESP_OK){
   usb_serial_jtag_vfs_use_driver();
   printf("@USB buffered crc32\n");
 }else printf("@USB failed, local only\n");
#if TRACE_ON
 perf_start();
#endif
 if(inbox&&xTaskCreatePinnedToCore(rf_loop,"v24-rf",9216,NULL,4,&rf_task,0)==pdPASS){
    if(xTaskCreatePinnedToCore(task,"v24-io",6144,NULL,5,NULL,0)!=pdPASS)printf("@ERR io-task\n");
 }else printf("@ERR rf-task\n");
 printf("@MEM internal=%u psram=%u\n",(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}
