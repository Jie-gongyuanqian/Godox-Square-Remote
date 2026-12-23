// No USB access: dispatch calls fake emit_frame(), including test and failure cases.
static void emitted(unsigned covered,unsigned on,bool hss){
 unsigned modes=0,off=0,powers=0;
 assert(!test_count&&tx&&fr[hss?tx-1:0]==(0xa950b300u+hss));
 for(int i=!hss;i<tx-hss;i++){
    unsigned low=fr[i]&0xffff,addr=(fr[i]>>16)&255;
    assert(addr>=10&&addr<=13);
    unsigned bit=1u<<(addr-10);
    if(low==0xbcff){assert(!modes);off|=bit;}
    else if(low==0xb101)modes|=bit;
    else{assert((low&0xff00)==0xbc00&&(modes&bit));powers|=bit;}
 }
 assert(powers==on&&modes==on&&off==(covered&~on));
}
static void scenes_test(void){
 remote_cmd=false;st=(View){.cfg=initial};dirty=false;
 Legacy prev={0};Profile converted;
 memcpy(&prev,&initial,V21_BYTES);
 memcpy((unsigned char*)&prev+V21_BYTES,(const unsigned char*)&initial+offsetof(Profile,step),V23_BYTES-V21_BYTES);
 for(size_t i=0;i<3;i++){
   const size_t sizes[]={V21_BYTES,V22_BYTES,V23_BYTES};
   assert(from_legacy(&prev,sizes[i],&converted)&&!memcmp(&converted,&initial,sizeof initial));
 }
 assert(!from_legacy(&prev,39,&converted));
 char buffer[CFG_SIZE];dump_version(&initial,buffer,23);
 assert(parse_cfg(buffer,&converted)&&!memcmp(&converted,&initial,sizeof initial));
 for(unsigned a=1;a<16;a++)for(unsigned on=a;;on=(on-1)&a){
    C=initial;C.active=a;C.n=group_count(a);C.live=(Levels){on,{60,50,40,30}};C.step=10;
    Profile start=C;
    if(on){
       do_it("set link +");assert(tx==3*(int)group_count(on));
       for(int i=0;i<4;i++)assert(C.live.p[i]==start.live.p[i]-((on&(1u<<i))?10:0));
       do_it("fast * -");assert(!memcmp(&start,&C,sizeof C)&&dirty);
       do_it("end *");assert(!dirty&&tx==3*(int)group_count(on));
    }else deny("set link +","OFF");
    for(int g=0;g<4;g++)if(a&(1u<<g)){
       char cmd[32];snprintf(cmd,sizeof cmd,"solo %c",'A'+g);
       do_it(cmd);assert(st.solo==(1u<<g)&&!memcmp(&C,&start,sizeof C));emitted(a,1u<<g,false);
       snprintf(cmd,sizeof cmd,"set %c - +",'A'+g);do_it(cmd);
       assert(st.audition.p[g]==start.live.p[g]-10&&!memcmp(&C,&start,sizeof C));
       do_it("sync");emitted(a,1u<<g,false);
       deny("set link +","SOLO_ACTIVE");deny("fast * -","SOLO_ACTIVE");
       deny("pref id+","SOLO_ACTIVE");deny("mode C M","SOLO_ACTIVE");
       do_it("solo off");emitted(a,on,false);assert(!st.solo&&!memcmp(&start,&C,sizeof C));
    }
    if(!on)break;
 }
 C=initial;C.step=10;C.active=15;C.n=4;C.live=(Levels){15,{100,78,0,6}};
 do_it("set link -");assert(!memcmp(&C.live,&(Levels){15,{100,80,10,16}},sizeof(Levels)));
 do_it("set link +");assert(!memcmp(&C.live,&(Levels){15,{90,70,0,6}},sizeof(Levels)));
 C.step=1;C.live=(Levels){15,{100,78,62,30}};
 do_it("set link -");assert(!memcmp(&C.live,&(Levels){15,{100,80,65,33}},sizeof(Levels)));
 C.live=(Levels){14,{93,77,62,30}};do_it("set link +");
 assert(!memcmp(&C.live,&(Levels){14,{93,76,61,29}},sizeof(Levels)));
 C.live=(Levels){15,{60,50,60,40}};C.step=10;do_it("hss on");
 do_it("set link -");assert(!memcmp(&C.live,&(Levels){15,{40,60,70,50}},sizeof(Levels)));
 assert(C.pre_hss_power[0]==60&&fr[tx-1]==0xa950b301);
 do_it("mode C OFF");do_it("config save 1");assert(!tx&&C.slot_hss==1&&C.slot_active[0]==15&&C.slot[0].on==11);
 do_it("solo D");emitted(15,8,true);
 do_it("fast D -");do_it("end D");assert(!dirty&&C.live.p[3]==50&&st.audition.p[3]==60);
 do_it("solo B");emitted(15,2,true);assert(st.audition.p[3]==50);
 deny("set A - +","SOLO_ACTIVE");deny("test C","OFF");
 nowms+=5000;do_it("test all");assert(test_count==1&&st.solo==2&&fr[tx-1]==0xa950b301);
 do_it("set preset 2");assert(!st.solo&&C.active==3&&C.live.on==2&&!C.hss);emitted(15,2,false);
 do_it("pref ch+");do_it("pref id+");assert(C.ch==11&&C.id==8);
 do_it("set preset 1");emitted(15,11,true);assert(C.hss&&C.ch==11&&C.id==8&&C.active==15&&!memcmp(&C.live,&C.slot[0],sizeof(Levels)));
 do_it("hss off");assert(C.live.p[0]==40);
 do_it("group C remove");do_it("mode D OFF");do_it("config save 4");
 assert(!tx&&C.slot_active[3]==11&&C.slot[3].on==3);
 do_it("set preset 1");do_it("solo D");
 Profile restore=C;Levels out=st.audition;
 for(int i=1;i<=10;i++){
    reset();fail=i;assert(dispatch("set preset 4")&&!test_count&&tx<=32&&st.solo==8);
    assert(!memcmp(&C,&restore,sizeof C)&&!memcmp(&out,&st.audition,sizeof out));
 }
 do_it("set preset 4");assert(!st.solo&&C.active==11&&C.live.on==3&&C.ch==11&&C.id==8&&!C.hss);
 emitted(15,3,false);roundtrip(C);
 deny("set preset 5","BAD_COMMAND");deny("config save 0","BAD_COMMAND");
 do_it("pref factory");assert(!memcmp(&C,&factory,sizeof C));
 do_it("set preset 4");emitted(15,15,false);do_it("set preset 1");emitted(15,1,false);
 assert(C.live.p[0]==50&&C.active==1);
 do_it("set preset 2");emitted(3,3,false);assert(C.live.p[0]==50&&C.live.p[1]==60);
 do_it("set preset 3");emitted(7,7,false);assert(C.live.p[2]==60);
 puts("PASS V21-V23 NVS, 80 visibility/mute pairs, ALL clamps, SOLO restore/guards, SYNC, preset channels/HSS/masks, injected radio failures and factory scenes");
}
