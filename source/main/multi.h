#pragma once
#include <stdbool.h>
typedef struct {int power,count,hz;} Multi;
static inline int multi_encode(Multi b){
 return 0x1000000|(b.power<<16)|(b.count<<8)|b.hz;
}
static inline bool multi_decode(int p,Multi *out){
 if((unsigned)p>>24!=1)return false;
 Multi b={(p>>16)&255,(p>>8)&255,p&255};
 if(b.power<50||b.power>70||b.power%10||b.count<2||b.count>10||b.hz<1||b.hz>10)return false;
 *out=b;return true;
}
