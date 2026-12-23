// One input coordinator, one RF consumer. Only value copies cross the lock.
// The head belongs to RF once popped. The tail may be replaced only while
// pending, never through an ordered barrier. Commands over USB keep a receipt.
#include "tx_fifo.h"
static TxQueue queue;
static unsigned generation;
static int64_t last_power;
static TaskHandle_t rf_task;
static char bulk[CMD_SIZE]; // One exclusive long JSON import at a time.
static bool bulk_busy;
static unsigned exclusive_count;
static volatile bool key_down;
static int64_t save_after;
static bool defer_save;

// Even when held against the limit for seconds, wait after release.
static uint32_t released;
void v24_hold(bool down){
 if(down==__atomic_load_n(&key_down,__ATOMIC_RELAXED))return;
 if(!down)__atomic_store_n(&released,(uint32_t)esp_timer_get_time(),__ATOMIC_RELEASE);
 __atomic_store_n(&key_down,down,__ATOMIC_RELEASE);
}
static bool just_released(void){
 uint32_t last=__atomic_load_n(&released,__ATOMIC_ACQUIRE);
 return last&&(uint32_t)((uint32_t)esp_timer_get_time()-last)<SAVE_AFTER_US;
}
static bool holding(void){return __atomic_load_n(&key_down,__ATOMIC_ACQUIRE);}
static void event_of(View *v,const char *s){
 size_t n=strlen(s);if(n>=sizeof v->event)n=sizeof v->event-1;memcpy(v->event,s,n);v->event[n]=0;
 v->rev++;
}
static void push_job(Job j,const char *cmd){
 View next;
 portENTER_CRITICAL(&mux);
 next=published;j.generation=generation;
 bool busy=bulk_busy;
 portEXIT_CRITICAL(&mux);
 bool query=query_cmd(cmd),local=j.seq<0;
 j.large=strlen(cmd)>=sizeof j.cmd;
 j.exclusive=j.large||strstr(cmd," remove")||!strcmp(cmd,"pref factory")||
       !strcmp(cmd,"scan")||!strncmp(cmd,"test ",5)||!strcmp(cmd,"lock");
 const char *err=NULL;
 // Allow USB set/sync behind a test or import, with no premature projection.
 // Do not arm an additional trigger behind an exclusive transaction.
 bool defer=next.busy&&!local&&!query&&!j.exclusive;
 if(!rf_task||(!query&&next.busy&&!defer)||(j.large&&busy))err="BUSY";
 else if(!query&&scanning())err="SCANNING";
 if(defer)j.exclusive=true;
 if(err){
    if(!local){reject(j.seq,err);return;}
 }else{
    if(j.large)strcpy(bulk,cmd);else strcpy(j.cmd,cmd);
    if(!query&&!j.exclusive)err=v24_project(&next,cmd,!local);
    if(!err&&local)power_snapshot(&j,&next);
    // USB errors still go to the owner for canonical replies and command log.
    if(err&&!local)j.exclusive=true;
 }
 int accepted=0;
 portENTER_CRITICAL(&mux);
 if(j.generation!=generation)err="STALE";
 else if(!err||!local)accepted=enqueue(&queue,j);
 if(!accepted){
   if(local)event_of(&published,err?err:"BUSY");
 }else{
   if(j.large)bulk_busy=true;
   if(!query){
      if(!j.exclusive){
         published.cfg=next.cfg;published.solo=next.solo;published.audition=next.audition;
         event_of(&published,j.kind==FAST?"FAST":"AIM");
      }else {exclusive_count++;published.busy=true;}
   }
 }
 portEXIT_CRITICAL(&mux);
#if TRACE_ON
 if(accepted==2)perf_merge++;
 if(!accepted&&!err)TRACE("full",j.kind,0,0,0);
#endif
 if(accepted)xTaskNotifyGive(rf_task);
 else if(!local)reject(j.seq,err?err:"BUSY");
}
static bool pop_job(Job *j,TickType_t *sleep){
 bool got=false;
 int64_t t=esp_timer_get_time();
 int gap=POWER_US;
#if BENCH_INPUT && TRACE_ON
 if(bp_delay>0)gap=bp_delay*1000;
#endif
 portENTER_CRITICAL(&mux);
 if(queue.count){
   Job *front=&queue.data[queue.head];
   int64_t wait=last_power+gap-t;
   if(last_power&&queue.count==1&&draft(front)&&wait>0)
      *sleep=pdMS_TO_TICKS((wait+999)/1000);
   else {
      *j=tx_take(&queue);got=true;
      if(j->kind!=ORDERED)last_power=t;
   }
 }
 portEXIT_CRITICAL(&mux);
 return got;
}
// Only abandon a superseded power batch between complete B1/BC pairs.
// A waiting mode, preset, query or trial flash is always a hard barrier.
static bool superseded(const Job *j){
 portENTER_CRITICAL(&mux);
 const Job *next=&queue.data[queue.head];
 bool skip=queue.count&&next->kind!=ORDERED&&next->generation==j->generation&&
           (next->mask&j->mask)==j->mask;
 portEXIT_CRITICAL(&mux);
 return skip;
}
static void complete(const Job *j,const char *cmd,const char *err){
 bool query=query_cmd(cmd);
 if(j->seq>0){
   memmove(st.logs[1],st.logs[0],2*sizeof(st.logs[0]));
   const char *name=!strncmp(cmd,"config put ",11)||!strncmp(cmd,"config replace ",15)?"JSON import":
                    !strcmp(cmd,"config get")?"JSON export":cmd;
   snprintf(st.logs[0],sizeof(st.logs[0]),"%s %.22s",err?"ERR":"OK",name);
   st.log_rev++;
 }
 portENTER_CRITICAL(&mux);
 if(j->large)bulk_busy=false;
 if(j->seq>0){published.log_rev=st.log_rev;memcpy(published.logs,st.logs,sizeof st.logs);}
 if(!query){
   if(j->exclusive&&j->generation==generation&&exclusive_count)exclusive_count--;
   published.sent=st.sent;
   if(err&&j->generation==generation){
     // Discard dependent speculation on failure, including queued trial flashes.
     generation++;exclusive_count=0;
     published.cfg=st.cfg;published.solo=st.solo;published.audition=st.audition;
     published.locked=st.locked;published.busy=false;
     event_of(&published,err);
   }else if(!err&&j->generation==generation){
     if(j->exclusive){
        published.cfg=st.cfg;published.solo=st.solo;published.audition=st.audition;
        published.locked=st.locked;published.busy=exclusive_count!=0;
        event_of(&published,frame?"SENT":"SAVED");
     }else{
        // Keep the preview generation independent from acknowledgements. A
        // late ACK must never cancel a new touch or stop an active repeat.
        published.ack++;
        published.result=!strcmp(cmd,"sync")?1:!strncmp(cmd,"config save ",12)?2:0;
     }
   }
 }
 portEXIT_CRITICAL(&mux);
}
static void io_submit(long seq,const char *cmd,int64_t t){
 push_job((Job){.queued=t,.seq=seq},cmd);
}
