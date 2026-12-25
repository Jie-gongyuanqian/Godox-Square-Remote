#pragma once
#include "control.h"
typedef struct {
 Profile cfg; // Normal scene, also the unmodified resume point while in SOLO.
 uint8_t solo; // one-hot, RAM only
 Levels audition;
 unsigned sent,rev,ack,result;
 bool locked,busy;
 int battery,mv;
 unsigned log_rev;
 char logs[3][33];
 char event[30];
} View;
static inline Profile operating(const View *v){
 Profile c=v->cfg;
 if(v->solo)c.live=v->audition;
 return c;
}
void v24_start(void);
bool v24_get(View *out);
bool v24_local(const char *command);
void v24_battery(int pc,int mv);
const char *v24_project(View *next,const char *cmd,bool usb);
void v24_hold(bool down);
