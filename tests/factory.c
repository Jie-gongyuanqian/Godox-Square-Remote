#include "control.h"
#include <assert.h>
int main(int argc,char **argv){
 char json[CFG_SIZE];Profile parsed={0};
 if(argc==2&&!strcmp(argv[1],"parse")){
    if(!fgets(json,sizeof json,stdin))return 2;
    json[strcspn(json,"\r\n")]=0;
    if(!parse_cfg(json,&parsed))return 1;
    dump_cfg(&parsed,json);puts(json);return 0;
 }
 assert(valid_profile(&factory)&&factory.id==0&&factory.ch==1&&factory.active==3);
 dump_cfg(&factory,json);
 assert(parse_cfg(json,&parsed)&&!memcmp(&parsed,&factory,sizeof factory));
 assert(factory.slot[0].on==1&&factory.slot[1].on==3&&factory.slot[2].on==7&&factory.slot[3].on==15);
 for(int i=0;i<SLOTS;i++){
    assert(factory.slot_active[i]==factory.slot[i].on&&!factory.slot_hss);
    for(int g=0;g<NGR;g++)assert(factory.slot[i].p[g]==((i<3&&!g)?50:60));
 }
 puts(json);
}
