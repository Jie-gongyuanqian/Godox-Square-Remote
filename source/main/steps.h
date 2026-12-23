#pragma once
// Wire levels are tenths of a stop below 1/1. Plus means more light.
static inline int next_power(int p,int step,int plus,int limit){
 int dir=plus?-1:1;
 if(step==10)p+=dir*10;
 else if(step==1)p+=dir;
 else do {p+=dir;} while(p>30&&p<limit&&p%10!=0&&p%10!=3&&p%10!=7);
 return p<30?30:p>limit?limit:p;
}
