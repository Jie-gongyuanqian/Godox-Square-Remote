#pragma once
#include "txv1/tx_core.h"
#include "multi.h"
// Only configure the selected group. No trigger frame belongs in this plan.
static inline bool multi_plan(int group,int ch,int p,tx_plan_t *plan){
 Multi b;
 if((group<0||group>=5)||ch<1||ch>32||!plan||!multi_decode(p,&b))return false;
 tx_config_t prev;tx_defaults(&prev);prev.channel=ch;prev.id=7;
 tx_config_t next=prev;
 tx_group_t *g=&next.groups[group];
 g->enabled=1;g->mode=2;g->multi_power=b.power;g->count=b.count;g->hz=b.hz;
 if(tx_plan(&next,&prev,true,plan)||plan->count!=4)return false;
 const unsigned fields[4]={0xb102,0xbd00u|b.power,0xbe00u|b.count,0xbf00u|b.hz};
 for(int k=0;k<4;k++){
  if(plan->frames[k].kind!=0xa9||plan->frames[k].payload!=(((10u+group)<<16)|fields[k]))return false;
 }
 return true;
}
