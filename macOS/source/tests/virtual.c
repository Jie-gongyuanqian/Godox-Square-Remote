// Runs the actual V24.1 command dispatcher with its upstream fake radio.
// No serial devices, sockets or signals are used.
#include "../src/Bridge.h"
#define main firmware_test_main
#include "../../../tests/core.c"
#undef main
#include <zlib.h>
#include <unistd.h>
#include <fcntl.h>
static char data[4096];
static size_t cursor;
uint32_t checksum(const char *s){return (uint32_t)crc32(0,(const Bytef*)s,(unsigned)strlen(s));}
int find_board(char *out,int cap){snprintf(out,cap,"virtual");return 1;}
int open_board(const char *p){
    assert(!strcmp(p,"virtual"));st.cfg=initial;remote_cmd=true;
    return open("/dev/null",O_RDONLY);
}
int send_uart(int fd,const char *line){
    char tmp[800],hex[12],cfg[CFG_SIZE],words[1025]="",body[3000];
    strcpy(tmp,line);
    char *star=strrchr(tmp,'*');
    assert(star);star[-1]=0;snprintf(hex,sizeof hex,"%08x\n",checksum(tmp));assert(!strcmp(star+1,hex));
    char *rest;long seq=strtol(tmp+5,&rest,10);assert(*rest==' ');
    reset();const char *error=dispatch(rest+1);
    if(error)fprintf(stderr,"%s rejected: %s\n",rest+1,error);
    dump_cfg(&st.cfg,cfg);
    if(!error)for(int i=0;i<tx;i++)sprintf(words+i*8,"%08X",fr[i]);
    Profile current=operating(&st);
    snprintf(body,sizeof body,"{\"seq\":%ld,\"ok\":%d,\"err\":\"%s\",\"frames\":%d,\"tx\":\"%s\",\"locked\":0,\"solo\":%u,\"output\":[%d,%d,%d,%d,%d],\"cfg\":%s}",seq,!error,error?error:"",tx,words,st.solo,LVARGS(current.live),cfg);
    unsigned sum=checksum(body);body[strlen(body)-1]=0;
    snprintf(data,sizeof data,"@V24R %s,\"crc\":\"%08x\"}\n",body,sum);cursor=0;
    return 0;
}
int read_uart(int fd,void *buf,int n,int timeout){
    int k=(int)strlen(data+cursor);if(k>n)k=n;if(k>79)k=79;
    memcpy(buf,data+cursor,k);cursor+=k;return k;
}
int local_listener(int port){abort();}
int local_client(int server){abort();}
int session_lock(const char *path){abort();}
void set_keys(int on){abort();}
