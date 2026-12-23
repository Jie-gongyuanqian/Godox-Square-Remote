#include <assert.h>
#include "v24.h"
static int fail,tx,nowms,test_count,commits;static int at[128];static unsigned fr[128];
static View st;static bool dirty,remote_cmd;static int64_t last_test=-5000000;
static bool emit_frame(tx_frame_t f){
 assert(tx<128);at[tx]=nowms;
 if(f.kind==0xd5){assert(f.payload==9);test_count++;}
 else assert(f.kind==0xa9);
 fr[tx++]=(unsigned)f.kind<<24|f.payload;return tx!=fail;
}
static void pause_ms(int ms){nowms+=ms;}
static int64_t esp_timer_get_time(void){return nowms*1000LL;}
static const char *persist(Profile c){assert(valid_profile(&c));st.cfg=c;commits++;dirty=false;return NULL;}
static void save_lock(bool b){st.locked=b;}
static bool scanning(void){return false;}
static bool scan_start(void){return true;}
#include "dispatch.inc"
static void reset(void){tx=test_count=fail=0;}
static void do_it(const char *s){
 reset();const char *e=dispatch(s);if(e){fprintf(stderr,"%s: %s\n",s,e);abort();}
 assert(valid_profile(&st.cfg));
}
static void deny(const char *s,const char *e){
 reset();Profile prev=st.cfg;const char *got=dispatch(s);assert(got&&!strcmp(got,e)&&!tx);
 assert(!memcmp(&prev,&st.cfg,sizeof prev));
}
static void sequence(unsigned *v,int n){
 assert(tx==n);for(int i=0;i<n;i++)assert(fr[i]==v[i]);
}
static void roundtrip(Profile c){
 char text[CFG_SIZE];Profile d={0};int n=dump_cfg(&c,text);
 assert(n<CFG_SIZE&&parse_cfg(text,&d)&&!memcmp(&c,&d,sizeof c));
 for(int i=0;i<n;i++){char old=text[i];text[i]=0;assert(!parse_cfg(text,&d));text[i]=old;}
}
#define EQ(...) do{unsigned tmp[]={__VA_ARGS__};sequence(tmp,sizeof tmp/sizeof(*tmp));}while(0)
#define C st.cfg
static const Profile initial={10,7,2,1,30,{3,{60,60,40,40}},
    {{1,{40,40,40,40}},{2,{40,40,40,40}},{3,{40,40,40,40}},{15,{60,60,60,60}}},3,0,{0},3,0,{0},1,1,{3,3,3,15},0};
#include "scenes_test.inc"
int main(void){
 char line[300],s[24];unsigned byte;int cnt=0,dec;
 FILE *f=fopen("bench/B-TT685II.csv","r");assert(f&&fgets(line,sizeof line,f));
 while(fgets(line,sizeof line,f)){
    assert(sscanf(line,"%x,%d,%23[^,]",&byte,&dec,s)==3);
    assert(read_power(0,s)==dec&&encode(false,dec)==(int)byte);cnt++;
 }fclose(f);assert(cnt==11);
 f=fopen("calibration.csv","r");cnt=0;assert(f&&fgets(line,sizeof line,f));
 while(fgets(line,sizeof line,f)){
    assert(sscanf(line,"%23[^,],%x,%d,",s,&byte,&dec)==3);
    assert(read_power(1,s)==dec&&encode(true,dec)==(int)byte);cnt++;
 }fclose(f);assert(cnt==10);
 C=initial;char buf[CFG_SIZE];dump_version(&C,buf,21);Profile migrated={0};
 assert(parse_cfg(buf,&migrated)&&!memcmp(&migrated,&initial,sizeof migrated));
 roundtrip(initial);roundtrip(factory);
 dump_version(&C,buf,22);
 assert(parse_cfg(buf,&migrated)&&!memcmp(&migrated,&initial,sizeof migrated));
 for(int x=0;x<=1;x++){
    int n=0;for(int i=0;i<=100;i++)if(encode(x,i)>=0){
       text_power(s,sizeof s,i);assert(read_power(x,s)==i);n++;
    }assert(n==(x?31:81));
 }
 do_it("step 0.1");do_it("set A - +");assert(C.live.p[0]==57);
 do_it("set A - -");assert(C.live.p[0]==60);
 do_it("set B S 1/128");for(int i=71;i<=80;i++){do_it("set B - -");assert(C.live.p[1]==i&&fr[1]==0xa90bbc00u+(unsigned)i);}
 deny("set B S -","LIMIT");do_it("set link -");assert(C.live.p[0]==63&&C.live.p[1]==80);do_it("set A - 1/64");deny("set B S 1/512","RANGE");
 for(int i=0;i<SLOTS;i++){char cmd[21];snprintf(cmd,sizeof cmd,"config save %d",i+1);do_it(cmd);assert(!tx&&C.slot[i].p[1]==80);}
 do_it("mode B OFF");EQ(0xa90bbcff,0xa90bbcff);
 do_it("set link +");assert(C.live.p[0]==57&&C.live.p[1]==80&&C.live.on==1&&tx==3);
 do_it("mode B M");EQ(0xa90bb101,0xa90bbc50,0xa90bbc50);
 assert(at[1]-at[0]>=20&&at[1]-at[0]<=40);
 do_it("set B S 1/4");do_it("set preset 2");assert(C.live.p[1]==80);
 do_it("mode A OFF");do_it("sync");EQ(0xa950b300,0xa90abcff,0xa90abcff,0xa90bb101,0xa90bbc50,0xa90bbc50);
 assert(at[3]-at[2]>=30&&at[3]-at[2]<=50);
 C=initial;C.slot_hss=2;do_it("hss on");
 EQ(0xa90ab101,0xa90abc28,0xa90abc28,0xa90bb101,0xa90bbc3c,0xa90bbc3c,0xa950b301);
 assert(C.live.p[0]==40&&C.live.p[1]==60&&!memcmp(C.pre_hss_power,initial.live.p,4));
 roundtrip(C);deny("set A - 1/64","HSS_LIMIT");deny("set A - -","HSS_LIMIT");
 do_it("step 0.1");do_it("set link +");assert(C.live.p[0]==37&&C.live.p[1]==57&&fr[tx-1]==0xa950b301);
 do_it("set B - -");assert(C.live.p[1]==58&&fr[tx-1]==0xa950b301);
 do_it("set preset 2");assert(C.live.on==2&&fr[tx-1]==0xa950b301);
 do_it("hss on");assert(!memcmp(C.pre_hss_power,initial.live.p,4));
 do_it("mode A M");assert(C.live.p[0]==40&&fr[tx-1]==0xa950b301);
 do_it("mode B OFF");do_it("set link +");EQ(0xa90ab101,0xa90abc25,0xa90abc25,0xa950b301);
 do_it("sync");assert(fr[tx-1]==0xa950b301);
 do_it("hss off");EQ(0xa950b300,0xa90bbcff,0xa90bbcff,0xa90ab101,0xa90abc3c,0xa90abc3c);
 assert(at[1]-at[0]>=30&&at[1]-at[0]<=50&&C.live.on==1&&!memcmp(C.live.p,initial.live.p,4));
 do_it("mode B M");assert(C.live.p[1]==60);
 do_it("hss on");do_it("test A");assert(test_count==1&&fr[tx-1]==0xa950b301);deny("test B","COOLDOWN");
 reset();fail=1;assert(dispatch("hss off"));assert(tx==1&&C.hss&&C.pre_hss_power[0]==60);
 do_it("hss off");do_it("step 1.0");do_it("set link +");assert(C.live.p[0]==50&&C.live.p[1]==50);
 int m=commits;do_it("fast * +");assert(dirty&&m==commits&&tx==4);
 do_it("fast * +");assert(C.live.p[0]==30&&C.live.p[1]==30);
 do_it("end *");assert(!dirty&&commits==m+1&&tx==6);
 do_it("lock");deny("sync","LOCKED");deny("test all","LOCKED");do_it("lock");
 remote_cmd=true;deny("fast A +","BAD_COMMAND");deny("lock","BAD_COMMAND");
 C.n=4;C.active=15;C.live.on=15;C.x=5;C.live.p[2]=97;C.slot[0]=C.live;C.slot_active[0]=15;do_it("hss on");roundtrip(C);
 assert(C.live.p[2]==40&&C.pre_hss_power[2]==97);
 for(int j=1;j<20;j++){reset();fail=j;bool ok=test_run(&C,0,emit_frame,pause_ms);assert(!ok&&test_count<=1);if(j<11)assert(!test_count);}
 remote_cmd=false;C=initial;
 do_it("group C add S");assert(C.active==7&&C.n==3&&C.live.on==3&&!tx);
 do_it("set C S 1/64");EQ(0xa90cb101,0xa90cbc3c,0xa90cbc3c);
 do_it("mode C OFF");EQ(0xa90cbcff,0xa90cbcff);
 do_it("mode C M");EQ(0xa90cb101,0xa90cbc3c,0xa90cbc3c);
 do_it("group D add S");assert(C.active==15&&!tx);
 do_it("set D S 1/32");EQ(0xa90db101,0xa90dbc32,0xa90dbc32);
 do_it("mode D OFF");EQ(0xa90dbcff,0xa90dbcff);
 do_it("mode D M");EQ(0xa90db101,0xa90dbc32,0xa90dbc32);
 do_it("config save 1");roundtrip(C);
 reset();fail=1;assert(dispatch("group C remove")&&C.active==15&&C.n==4&&tx==1);
 do_it("group C remove");EQ(0xa90cbcff);assert(C.active==11&&C.live.on==11&&C.slot[0].on==15&&C.slot_active[0]==15);
 deny("set C S +","GROUP");deny("mode C M","GROUP");deny("test C","OFF");
 do_it("group B remove");EQ(0xa90bbcff);assert(C.active==9&&C.n==2);roundtrip(C);
 do_it("sync");EQ(0xa950b300,0xa90ab101,0xa90abc3c,0xa90abc3c,0xa90db101,0xa90dbc32,0xa90dbc32);
 do_it("group A remove");EQ(0xa90abcff);assert(C.active==8&&C.n==1);roundtrip(C);
 deny("group D remove","LAST_GROUP");deny("set both","GROUP");
 do_it("group D type L");do_it("set D - 1/128");deny("set D - -","LIMIT");
 deny("set D - 1/256","LIMIT"); do_it("group D type S");do_it("set D - 1/256");
 deny("group D type L","PROFILE_CONFLICT");do_it("group D role 4");assert(C.role[3]==4);
 do_it("group A add X");assert(C.active==9&&C.live.on==8&&!tx);
 do_it("mode A M");do_it("hss on");do_it("group D remove");EQ(0xa90dbcff,0xa950b301);
 deny("pref ch+","HSS_PROFILE");do_it("hss off");assert(C.live.p[0]==60&&C.active==1);
 do_it("pref factory");EQ(0xa90abcff);assert(!memcmp(&C,&factory,sizeof C));roundtrip(C);
 do_it("pref ch-");do_it("pref id-");assert(C.ch==32&&C.id==99);
 do_it("pref ch+");do_it("pref id+");assert(C.ch==1&&C.id==0);
 do_it("pref idle");assert(C.idle==60);do_it("pref idle");assert(!C.idle);
 do_it("pref bright+");assert(C.brightness==2);do_it("pref usb");assert(!C.usb);roundtrip(C);
 remote_cmd=true;deny("sync","USB_LOCKED");deny("state","USB_LOCKED");deny("test A","USB_LOCKED");
 remote_cmd=false;do_it("pref usb");remote_cmd=true;deny("pref factory","BAD_COMMAND");
 C=initial;do_it("group D add X");
 char transfer[CMD_SIZE]="config put ";dump_cfg(&initial,transfer+11);
 deny(transfer,"REMOVE_FIRST");strcpy(transfer,"config replace ");dump_cfg(&initial,transfer+15);
 do_it(transfer);EQ(0xa90dbcff);assert(!memcmp(&C,&initial,sizeof C));
 for(unsigned active=1;active<=15;active++){
    C=factory;C.active=active;C.n=group_count(active);C.live.on=active;
    for(int k=0;k<SLOTS;k++)C.slot[k].on&=active;
    for(int g=0;g<NGR;g++)C.role[g]=g+1;
    roundtrip(C);do_it("sync");assert(tx==1+3*C.n);
    for(int k=1;k<tx;k++)assert(active&(1u<<(((fr[k]>>16)&255)-10)));
 }
 scenes_test();
 puts("PASS V22 migration, factory defaults, all 15 masks, C/D words, remove order/failure, three templates, USB gate, wireless wraps, system, import guards");
 puts("PASS calibration, 81/31 levels, steps, muted link, limits, V21 import, A-D JSON, 4 presets, HSS order, snapshot, fault recovery, fast keys, lock");
 return 0;
}
