#include <assert.h>
#include "tx_fifo.h"
static Job make(const char *s,View *v){
 Job j={0};strcpy(j.cmd,s);power_snapshot(&j,v);return j;
}
int main(void){
 View v={.cfg=factory};
 TxQueue q={0};
 for(int i=0;i<100;i++){
   v.cfg.live.p[0]=i;
   assert(enqueue(&q,make("fast A -",&v))==(i?2:1));
 }
 v.cfg.live.p[1]=53;
 assert(enqueue(&q,make("set B - +",&v))==2);
 assert(enqueue(&q,make("end *",&v))==2);
 v.cfg.live.p[0]=0;
 assert(enqueue(&q,make("set link +",&v))==1);
 Job f=tx_take(&q);
 assert(f.kind==FINAL&&f.mask==3&&f.target.p[0]==99&&f.target.p[1]==53);
 const char *controls[]={"hss on","hss off","solo A","solo off","mode B OFF","mode B M","set preset 4","test A","group B remove","sync","state","set B - off"};
 for(int i=0;i<12;i++){
    assert(enqueue(&q,make(controls[i],&v))==1);
    assert(enqueue(&q,make("fast A +",&v))==1);
    assert(draft(&q.data[q.head]));tx_take(&q);
    Job j=tx_take(&q);assert(!strcmp(j.cmd,controls[i])&&j.kind==ORDERED);
 }
 tx_take(&q);
 for(int i=0;i<FIFO_CAP-2;i++)assert(enqueue(&q,make("sync",&v))==1);
 assert(enqueue(&q,make("fast * +",&v))==1);
 assert(!enqueue(&q,make("test A",&v)));
 assert(enqueue(&q,make("fast * +",&v))==2);
 assert(enqueue(&q,make("end *",&v))==2);
 while(q.count)tx_take(&q);
 for(int i=0;i<FIFO_CAP-1;i++)assert(enqueue(&q,make("mode A M",&v))==1);
 assert(enqueue(&q,make("end A",&v))==1);
 assert(!enqueue(&q,make("end A",&v)));
 v.solo=2;v.audition=(Levels){2,{80,30,30,40}};
 f=make("fast B +",&v);assert(f.mask==2&&f.target.p[1]==30);
 puts("TX queue OK: absolute targets, merge, FIFO barriers, SOLO and release reserve");
}
