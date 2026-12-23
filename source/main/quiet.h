#pragma once
#include <stdint.h>
#define PASSES 4
#define BLOCK_SAMPLES (32*ROUNDS)
// A candidate must be among the quietest eight on three passes.
// Missing samples or an exceptionally noisy worst pass disqualify it.
static inline int rank_quiet(const uint32_t data[PASSES][32],int top[3],int hits[3]){
 uint64_t cost[3]={0};int count=0;
 for(int j=0;j<3;j++)top[j]=hits[j]=0;
 for(int i=0;i<32;i++){
  int good=0;uint64_t sum=0,worst=0;
  for(int r=0;r<PASSES;r++){
   uint64_t v=data[r][i];int lower=0,higher=0,valid=0;
   if(!v){good=0;break;}
   for(int c=0;c<32;c++)if(data[r][c]){
    valid++;lower+=data[r][c]<v;higher+=data[r][c]>v;
   }
   if(valid<28||lower>=24){good=0;break;}
   if(lower<8&&higher>=valid-8)good++;
   if(v>worst)worst=v;
   sum+=v;
  }
  if(good<3)continue;
  uint64_t score=sum+PASSES*worst;
  int j=count;
  while(j>0&&score<cost[j-1]){
   if(j<3){cost[j]=cost[j-1];top[j]=top[j-1];hits[j]=hits[j-1];}j--;
  }
  if(j<3){top[j]=i+1;hits[j]=good;cost[j]=score;if(count<3)count++;}
 }
 return count;
}
