#pragma once
#include "v24.h"
// Protected by mux. Only power drafts can be replaced. FINAL fences the
// release, as do every USB receipt, scene, mode, test and configuration edit.
enum { FIFO_CAP=24, POWER_US=90000, SAVE_AFTER_US=1700000 };
enum JobKind { ORDERED, FINE, FAST, FINAL };
typedef struct {
 int64_t queued;
 long seq;
 char cmd[48];
 unsigned generation;
 bool exclusive,large;
 uint8_t kind,mask;
 Levels target;
} Job;
typedef struct {Job data[FIFO_CAP];unsigned head,count;} TxQueue;
static inline bool draft(const Job *j){return j->kind==FINE||j->kind==FAST;}
static inline void power_snapshot(Job *j,const View *v){
 const char *s=j->cmd;
 char group=0;
 if(!strncmp(s,"fast ",5)){j->kind=FAST;group=s[5];}
 else if(!strncmp(s,"end ",4)){j->kind=FINAL;group=s[4];}
 else if(!strcmp(s,"set link +")||!strcmp(s,"set link -")){j->kind=FINE;group='*';}
 else if(strlen(s)==9&&!strncmp(s,"set ",4)&&!strncmp(s+5," - ",3)&&
         (s[8]=='+'||s[8]=='-')){j->kind=FINE;group=s[4];}
 else return;
 j->target=v->solo?v->audition:v->cfg.live;
 j->mask=(group=='*'?v->cfg.active:1u<<(group-'A'))&j->target.on;
}
static inline int enqueue(TxQueue *q,Job j){
 if(q->count&&j.kind!=ORDERED){
   Job *tail=&q->data[(q->head+q->count-1)%FIFO_CAP];
   if(draft(tail)&&tail->generation==j.generation){
     j.mask|=tail->mask;
     *tail=j;
     return 2;
   }
 }
 // A release can always be queued behind a full set of transactions.
 if(q->count>=FIFO_CAP-(j.kind==FINAL?0u:1u))return 0;
 q->data[(q->head+q->count++)%FIFO_CAP]=j;
 return 1;
}
static inline Job tx_take(TxQueue *q){
 Job j=q->data[q->head];q->head=(q->head+1)%FIFO_CAP;q->count--;
 return j;
}
