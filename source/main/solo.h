#pragma once
#include "txv1/tx_core.h"
// The other lamp must be manual or already off. Never retry the trigger.
static inline int solo_key(int selected,int peer){
 return 0x510000|(selected<<8)|peer;
}
typedef bool (*solo_send)(tx_frame_t,int);
typedef void (*solo_wait)(int);
static inline bool solo_run(int key,solo_send send,solo_wait wait){
 int peer=key&255,sel=(key>>8)&1;
 if(key!=solo_key(sel,peer)||(peer!=255&&(peer<30||peer>(sel?100:70))))return false;
 unsigned base=((11u-sel)<<16)|0xbc00u;
 tx_frame_t off={0xa9,base|255},restore={0xa9,base|peer},test={0xd5,9};
 bool ok=send(off,0);
 wait(25);
 if(ok)ok=send(off,1);
 wait(85);
 if(ok)ok=send(test,2);
 wait(220);
 // Restore even after a reported send failure.
 bool a=send(restore,3);wait(30);bool b=send(restore,4);
 return ok&&a&&b;
}
