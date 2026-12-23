#pragma once
#include "dsp/godox_rx.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
static inline bool rx_group_event(const gx_packet_t *p,int *g,int *power){
 const uint8_t prefix[]={0xaa,0xaa,0xaa,0xaa,0x18,0x6d,0x18,0x6d,0xa9};
 if(p->origin||p->channel!=10||p->wireless_id!=7||p->type!=0xa9||
    p->bits!=97||p->bytes!=13||(p->flags&~GX_LOW_CONFIDENCE)||
    memcmp(p->raw,prefix,sizeof(prefix))||
    p->raw[9]<10||p->raw[9]>14||
    ((p->raw[11]&1)!=(p->raw[12]>>7)))return false;
 *g=p->raw[9]-10;
 int v=p->raw[11];
 if(p->raw[10]==0xb1&&v<3){*power=256+v;return true;}
 if(p->raw[10]!=0xbc||(v>100&&v!=255))return false;
 *power=v;return true;
}
static inline void rx_text(char *s,size_t n,int p){
 if(p==255){snprintf(s,n,"OFF");return;}
 int stop=(p+9)/10;
 if(p%10)snprintf(s,n,"1/%d +0.%d",1<<stop,10-p%10);
 else snprintf(s,n,"1/%d",1<<stop);
}
