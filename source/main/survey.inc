#include "survey.h"
#include "txv1/tx_core.h"
Survey survey;
// Called only by the capture owner, between normal RX windows.
static void scan_tick(void){
 static uint64_t sums[32];static int valid[32];
 int step=progress()-1;
 if(step<0)return;
 static uint32_t data[PASSES][32];
 int pass=step/BLOCK_SAMPLES;
 if(!(step%BLOCK_SAMPLES)){for(int i=0;i<32;i++){sums[i]=0;valid[i]=0;}}
 int k=(step*13+step/32*7)%32;
 tx_rf_t rf;tx_rf(k+1,0,&rf);
 int lo=rf.target_khz/1000-1;
 sr_rx_prepare(lo);
 uint32_t us;
 if(!sr_rx_raw_fast(8192,true,&us)){
  uint32_t p=band_energy(sr_rx_buffer(),8192,(rf.target_khz-lo*1000)/500);
  if(p){valid[k]++;sums[k]+=p;}
 }
 if((step+1)%BLOCK_SAMPLES==0){
  for(int i=0;i<32;i++)data[pass][i]=valid[i]>=ROUNDS-2?sums[i]/valid[i]:0;
  printf("@PASS %d",pass+1);
  for(int i=0;i<32;i++)printf(" %u",(unsigned)data[pass][i]);
  printf("\n");
 }
 if(step+1<SAMPLES){publish_scan(step+2);return;}
 sr_rx_prepare(LO_MHZ);
 int found=rank_quiet(data,survey.top,survey.hits);
 printf("@SURVEY samples=%d top=%d,%d,%d hits=%d,%d,%d count=%d\n",SAMPLES,survey.top[0],survey.top[1],survey.top[2],survey.hits[0],survey.hits[1],survey.hits[2],found);
 publish_scan(found?-1:-2);
}
