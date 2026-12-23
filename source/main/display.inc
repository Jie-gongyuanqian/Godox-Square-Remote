// A single LVGL surface. The same geometry describes touch targets and pixels.
static lv_layer_t *canvas;
static inline bool intersects(int x,int y,int w,int h){
 if(!canvas)return true;
 const lv_area_t *clip=&canvas->_clip_area;
 return x<=clip->x2&&x+w>clip->x1&&y<=clip->y2&&y+h>clip->y1;
}
static void hit(int id,int x,int y,int w,int h){
 if(!canvas&&id&&ntarget<(int)(sizeof targets/sizeof *targets))targets[ntarget++]=(Hit){x,y,w,h,id};
}
static void rect(int x,int y,int w,int h,int r,unsigned fill,unsigned edge,int width){
 if(!canvas||w<1||h<1||!intersects(x,y,w,h))return;
 lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
 d.bg_color=lv_color_hex(fill);d.bg_opa=LV_OPA_COVER;d.radius=r;
 d.border_width=width;d.border_color=lv_color_hex(edge);d.border_opa=LV_OPA_COVER;
 lv_area_t a={x,y,x+w-1,y+h-1};lv_draw_rect(canvas,&d,&a);
}
static void slab(int x,int y,int w,int h,int r,unsigned fill){rect(x,y,w,h,r,fill,0,0);}
static void stroke(int x1,int y1,int x2,int y2,int w,unsigned color,int dash){
 if(!canvas||!intersects((x1<x2?x1:x2)-w,(y1<y2?y1:y2)-w,abs(x2-x1)+2*w+1,abs(y2-y1)+2*w+1))return;
 lv_draw_line_dsc_t d;lv_draw_line_dsc_init(&d);
 d.p1.x=x1;d.p1.y=y1;d.p2.x=x2;d.p2.y=y2;d.width=w;d.color=lv_color_hex(color);
 d.round_start=d.round_end=!dash;d.dash_width=dash;d.dash_gap=dash?5:0;
 lv_draw_line(canvas,&d);
}
static int textwidth(const char *s,const lv_font_t *font){
 lv_point_t sz={0};lv_text_get_size(&sz,s,font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
 return sz.x;
}
static void label(int x,int cy,int w,const lv_font_t *font,unsigned color,lv_text_align_t align,const char *fmt,...){
 if(!canvas)return;
 int h=lv_font_get_line_height(font);
 if(!intersects(x,cy-h/2,w,h+2))return;
 char s[96];va_list ap;va_start(ap,fmt);vsnprintf(s,sizeof s,fmt,ap);va_end(ap);
 if(!*s)return;
 #ifdef STUDIO_SIM
 if(textwidth(s,font)>w)fprintf(stderr,"overflow %s %d > %d (%d,%d)\n",s,textwidth(s,font),w,x,cy);
 #endif
 lv_draw_label_dsc_t d;lv_draw_label_dsc_init(&d);d.text=s;d.font=font;
 d.text_local=1;d.color=lv_color_hex(color);d.align=align;
 lv_area_t a={x,cy-h/2,x+w-1,cy-h/2+h+1};
 lv_draw_label(canvas,&d,&a);
}
static void btn(int id,int x,int y,int w,int h,const char *text,const lv_font_t *font,bool orange){
 bool inset=id==CHINC||id==CHDEC||id==IDINC||id==IDDEC||
            (id>=TYPE&&id<TAG+NGR);
 unsigned fg=orange?INK:id==SYNC?GREEN:id==HSS?SOFT:FG;
 hit(id,x,y,w,h);slab(x,y,w,h,14,orange?HOT:inset?LIFT:PANEL);
 label(x,y+h/2,w,font,fg,MID,"%s",text);
}
static void toggle(int x,int y,bool on){
 slab(x,y,61,33,17,on?HOT:EDGE);slab(x+(on?31:4),y+4,25,25,13,on?INK:FG);
}
static void battery_icon(int x,int y){
 int p=view.battery,n=p<0||p>100?-1:(p+19)/20;
 unsigned c=n<0?SOFT:n<=1?0xFF6359:n==2?0xFFB344:GREEN,rim=n<=1?c:SOFT;
 rect(x,y,46,20,5,INK,rim,2);slab(x+47,y+6,4,8,2,rim);
 if(n<0)slab(x+16,y+9,14,2,1,SOFT);
 else for(int j=0;j<5;j++)slab(x+4+8*j,y+4,6,12,1,j<n?c:EDGE);
}
static void group_card(int g,int x,int y,int w,int h){
 if(!intersects(x,y,w,h+5))return;
 const Profile *c=&view.cfg;
 Levels live=output_levels();
 bool on=live.on&(1u<<g),selected=linked?on:g==sel,hot=selected&&on;
 bool paused=view.solo&&!on&&(c->live.on&(1u<<g));
 const char *mode=on?"M":paused?"暂停":"OFF";
 bool grid=w<300,one=h>160,limit_hss=on&&c->hss&&ext(c,g)&&live.p[g]==40;
 unsigned fg=on?FG:paused?0x747D88:OFFTEXT,badge=hot?HOT:PANEL,letter=hot?INK:fg;
 hit(CARD+g,x,y,w,h);
 const Number *num=number_for(g,live.p[g],c->n);
 const char *role=c->role[g]?role_name(g):"";
 const char *hint=limit_hss?"HSS下限":on||paused?role:"静音";
 if(grid||one){
   int a=w-76,mid=one?y+126:y+78;
   hit(MUTE+g,x,y,56,53);hit(MUTE+g,x+a-8,y,84,51);
   // The opaque root already cleared the interior. Only draw the card
   // outline if this stripe can touch its rounded edge.
   const lv_area_t *a_clip=canvas?&canvas->_clip_area:NULL;
   if(a_clip&&(a_clip->x1<x+6||a_clip->x2>=x+w-6||a_clip->y1<y+8||a_clip->y2>=y+h-8))
      rect(x,y,w,h,17,INK,LIFT,1);
   rect(x+6,y+6,43,40,12,badge,HOT,selected&&!on?2:0);
   label(x+6,y+26,43,M26,letter,MID,"%c",'A'+g);
   label(x+55,y+26,w-121,CN,limit_hss?HOT:SOFT,LEFT,"%s",hint);
   slab(x+a+2,y+10,60,32,12,PANEL);
   label(x+a+2,y+26,60,paused?CN:M16,on?HOT:SOFT,MID,"%s",mode);
   label(x+6,mid,w-12,num->font,fg,MID,"%s",num->text);
   if(one)label(x,y+h-34,w,CN,SOFT,MID,"下限 %s    /    %s EV",limit_hss?"1/16":low_text(g),step_text(effective_step(g)));
 }else{
   hit(MUTE+g,x,y,76,h);hit(MUTE+g,x+w-91,y,91,h);
   rect(x,y+2,76,h-4,17,badge,HOT,selected&&!on?2:0);
   label(x,y+h/2,76,M48,letter,MID,"%c",'A'+g);
   label(x+78,y+44,268,num->font,fg,MID,"%s",num->text);
   if(*hint)label(x+76,y+88,271,CN,limit_hss?HOT:SOFT,MID,"%s    %s EV",hint,step_text(effective_step(g)));
   else label(x+76,y+88,271,CN,SOFT,MID,"下限 %s    /    %s EV",low_text(g),step_text(effective_step(g)));
   slab(x+w-86,y+h/2-24,78,48,15,PANEL);
   label(x+w-86,y+h/2,78,paused?CNM:M20,on?HOT:SOFT,MID,"%s",mode);
   if(y<180)slab(x+92,y+h+3,w-100,1,0,LIFT);
 }
}
static void home_screen(void){
 const Profile *c=&view.cfg;
 if(intersects(0,0,480,62)){
 hit(HEADER,0,0,145,60);slab(14,12,124,44,14,PANEL);
 if(c->id)label(14,34,124,M16,FG,MID,"CH%02d  ID%02d",c->ch,c->id);
 else label(14,34,124,M16,FG,MID,"CH%02d ID OFF",c->ch);
 hit(STEP,144,12,80,44);slab(144,12,80,44,14,PANEL);
 label(144,34,80,M16,HOT,MID,"%s EV",step_text(c->step));
 btn(HSS,231,12,65,44,"HSS",M16,c->hss);
 if(c->n<4)btn(ADD,304,12,43,44,"+",M26,false);
 battery_icon(355,24);
 hit(HAMBURGER,412,0,68,62);slab(414,12,52,44,14,PANEL);
 for(int i=-1;i<=1;i++)stroke(428,34+i*8,452,34+i*8,3,HOT,0);
 }
 if(intersects(0,65,480,242)){
 int j=0;
 for(int i=0;i<NGR;i++)if(active(i)){
    bool grid=c->n>2;
    group_card(i,14+(grid?230*(j%2):0),67+121*(grid?j/2:j),grid?222:452,c->n==1?234:113);j++;
 }
 if(c->n==3){
   hit(ADD,244,188,222,113);slab(244,188,222,113,19,INK);
   for(int dy=0;dy<=105;dy+=105)stroke(259,192+dy,451,192+dy,2,EDGE,8);
   for(int dx=0;dx<=214;dx+=214)stroke(248+dx,203,248+dx,286,2,EDGE,8);
   label(247,242,216,M26,SOFT,MID,"+  %c",'A'+member(15&~c->active));
 }
 }
 if(intersects(0,308,480,62)){
 btn(MINUS,14,310,107,58,"-",M36,false);
 btn(PLUS,359,310,107,58,"+",M36,false);
 Levels live=output_levels();
 bool enabled=live.on&(1u<<sel);
 if(linked){
    char letters[NGR+1]={0};int n=0;
    for(int g=0;g<NGR;g++)if(live.on&(1u<<g))letters[n++]='A'+g;
    label(123,338,234,CNM,HOT,MID,"联调 %s   %s EV",letters,step_text(effective_step(sel)));
 }else if(!enabled){
    label(123,338,234,CNM,SOFT,MID,"%c  已关闭",'A'+sel);
 }else{
    label(123,326,234,CNM,HOT,MID,"%s %c    %s EV",view.solo?"独亮":"调节",'A'+sel,step_text(effective_step(sel)));
    int cap=limit(c,sel),mark=(24*(cap-live.p[sel])+cap/2)/cap;
    for(int i=0;i<=24;i++){
       int h=i==mark?19:!(i%4)?13:7;
       slab(143+i*8,360-h,i==mark?4:3,h,1,i==mark?FG:i<mark?HOT:EDGE);
    }
 }
 }
 if(!intersects(0,376,480,104))return;
 const int ids[4]={LINK,SOLO,PRESET_KEY,SYNC};
 const char *names[4]={"ALL","SOLO","预设","SYNC"};
 for(int k=0;k<4;k++){
    int x=14+115*k;
    bool hot=(k==0&&linked)||(k==1&&view.solo);
    unsigned fg=hot?INK:k==3?GREEN:k==0&&view.solo?OFFTEXT:FG;
    hit(ids[k],x,377,107,59);slab(x,377,107,59,22,hot?HOT:PANEL);
    label(x,406,107,k==2?CNM:M20,fg,MID,"%s",names[k]);
 }
 hit(LOCK,366,437,106,43);label(367,456,89,CN,SOFT,MID,"锁定");
 if(!painted.toast){
    if(view.solo)label(24,456,335,CN,SOFT,LEFT,"点数字切换独亮   /   SOLO 恢复");
    else label(24,456,335,CN,SOFT,LEFT,"PWR 试 %c   /   长按卡片设置",'A'+sel);
 }
}
static void title(const char *s){
 hit(BACK,0,0,82,68);label(12,36,51,M20,FG,MID,LV_SYMBOL_LEFT);
 label(82,36,316,CNL,FG,MID,"%s",s);
 hit(CLOSE,398,0,82,68);label(411,36,52,M20,SOFT,MID,LV_SYMBOL_CLOSE);
}
static void preset_screen(void){
 title("布光预设");
 const Profile *c=&view.cfg;
 Levels live=output_levels();
 for(int k=0;k<SLOTS;k++){
    int x=14+230*(k%2),y=68+183*(k/2);
    if(!intersects(x,y,222,175))continue;
    const Levels *p=&c->slot[k];
    bool h=c->slot_hss&(1u<<k);
    bool same=c->active==c->slot_active[k]&&h==c->hss&&!memcmp(p,&live,sizeof live);
    hit(SLOT+k,x,y,222,175);
    rect(x,y,222,175,18,PANEL,HOT,k==focus?2:0);
    label(x+16,y+25,52,M26,k==focus?HOT:FG,LEFT,"P%d",k+1);
    if(same)label(x+69,y+25,70,CN,GREEN,MID,"当前");
    label(x+143,y+25,62,M16,h?HOT:SOFT,RIGHT,"%s",h?"HSS":"");
    slab(x+15,y+46,192,1,0,EDGE);
    for(int g=0;g<NGR;g++){
       int cy=y+64+29*g;
       unsigned b=1u<<g;
       bool shown=c->slot_active[k]&b,on=p->on&b;
       char power[20];text_power(power,sizeof power,p->p[g]);
       label(x+16,cy,24,M16,on?HOT:SOFT,LEFT,"%c",'A'+g);
       if(!shown)label(x+43,cy,161,CN,OFFTEXT,RIGHT,"未启用");
       else{
          label(x+38,cy,43,M16,on?SOFT:OFFTEXT,LEFT,"%s",on?"M":"OFF");
          label(x+84,cy,122,M16,on?FG:OFFTEXT,RIGHT,"%s",power);
       }
    }
 }
}
static void menu_screen(void){
 title("菜单");
 const char *titles[]={"组别管理","无线设置","联机调试","系统设置"};
 const char *icons[]={"",LV_SYMBOL_WIFI,LV_SYMBOL_USB,LV_SYMBOL_SETTINGS};
 for(int i=0;i<4;i++){
    int x=15+230*(i%2),y=74+177*(i/2);
    if(!intersects(x,y,220,167))continue;
    bool hot=focus==i;unsigned fg=hot?HOT:SOFT;
    hit(TILE+i,x,y,220,167);rect(x,y,220,167,21,PANEL,HOT,hot?2:0);
    if(i==0){
       for(int k=0;k<4;k++)rect(x+88+25*(k%2),y+34+25*(k/2),20,20,5,
              k==3?PANEL:fg,fg,3);
    }else label(x,y+57,220,M48,fg,MID,"%s",icons[i]);
    label(x,y+121,220,CNL,hot?HOT:FG,MID,"%s",titles[i]);
 }
}
static void groups_screen(void){
 title("组别管理");
 for(int i=0;i<4;i++){
   int y=74+89*i;bool on=active(i);
   rect(14,y,452,81,16,PANEL,focus==i?HOT:PANEL,2);
   hit(SELECT+i,14,y,65,81);label(16,y+41,63,M26,on?PALE:SOFT,MID,"%c",'A'+i);
   btn(TYPE+i,82,y+13,131,55,low_text(i),M20,false);
   btn(TAG+i,221,y+13,121,55,role_name(i),CNM,false);
   hit(SWITCH+i,351,y,115,81);toggle(376,y+24,on);
   
 }
}
static void quick_screen(void){
 char title_text[30];snprintf(title_text,sizeof title_text,"%s %c 组",adding?"添加":"设置",'A'+edit);
 title(title_text);
 const char *desc[]={"标准","主流","改版超低"};
 const char *low[]={"1/128","1/256","1/1024"};
 for(int j=0;j<3;j++){
   int y=79+j*73;bool selected=focus==j;
   hit(CHOOSE+j,22,y,436,65);rect(22,y,436,65,15,PANEL,HOT,selected?2:0);
   label(45,y+33,152,CNM,selected?HOT:FG,LEFT,"%s",desc[j]);
   label(220,y+33,203,M26,selected?HOT:FG,RIGHT,"%s",low[j]);
 }
 btn(ROLE,22,304,436,54,"",CNM,false);
 label(45,331,151,CNM,SOFT,LEFT,"角色");label(221,331,203,CNM,FG,RIGHT,"%s",role_name(edit));
 if(adding)btn(OK,22,371,436,55,"添加并保持静音",CNM,true);
 else if(view.cfg.n>1)btn(REMOVE,22,371,436,55,"关灯并移除",CNM,false);
 else label(20,398,440,CNM,SOFT,MID,"至少保留一组");
}
static void wireless_screen(void){
 title("无线设置");const Profile *c=&view.cfg;
 for(int j=0;j<2;j++){
    int y=76+j*106;
    hit(CHFOCUS+j,14,y,452,96);rect(14,y,452,96,18,PANEL,focus==j?HOT:PANEL,2);
    btn(j?IDDEC:CHDEC,25,y+12,78,72,"-",M36,false);
    btn(j?IDINC:CHINC,377,y+12,78,72,"+",M36,false);
    label(119,y+48,82,M20,SOFT,RIGHT,"%s",j?"ID":"CH");
    if(j&&!c->id)label(209,y+48,145,M36,FG,MID,"OFF");
    else label(209,y+48,145,M48,FG,MID,"%02d",j?c->id:c->ch);
 }
 btn(HSS,14,288,222,66,c->hss?"HSS  ON":"HSS  OFF",M20,c->hss);
 btn(SYNC,244,288,222,66,LV_SYMBOL_REFRESH "  Sync",M20,false);
 btn(SCAN,14,365,452,60,scanning()?"正在扫频":"智能扫频",CNM,false);
}
static void usb_screen(void){
 title("联机调试");
 slab(14,75,452,70,17,PANEL);
 slab(34,102,14,14,7,usb_live?GREEN:EDGE);
 label(61,110,188,CNM,FG,LEFT,"%s",!usb_live?"未连接":painted.host?"Mac 已通信":"USB 已连接");
 label(242,110,204,M16,SOFT,RIGHT,"115200  baud");
 hit(USBSW,14,155,452,73);slab(14,155,452,73,17,PANEL);
 label(35,192,307,CNM,FG,LEFT,"串口控制    %s",view.cfg.usb?"允许":"已锁定");
 toggle(380,175,view.cfg.usb);
 label(25,257,425,CN,SOFT,LEFT,"最近三条指令");
 for(int i=0;i<3;i++){
    int y=277+49*i;bool hi=i==focus;
    if(!intersects(14,y,452,46))continue;
    hit(LOGROW+i,14,y,452,46);slab(14,y,452,46,12,hi?LIFT:PANEL);
    label(26,y+23,44,M16,hi?PALE:SOFT,LEFT,"0%d",i+1);
    char line[33];snprintf(line,sizeof line,"%s",view.logs[i][0]?view.logs[i]:"--");
    for(int j=strlen(line);j>0&&textwidth(line,M16)>380;j--)line[j-1]=0;
    label(63,y+23,389,M16,hi?FG:SOFT,LEFT,"%s",line);
 }
}
static void system_screen(void){
 title("系统设置");const Profile *c=&view.cfg;
 const char *light[]={"低","中","高"};
 for(int j=0;j<2;j++){
    int y=75+j*89;
    hit(j?BRIGHT:IDLE,14,y,452,80);
    rect(14,y,452,80,17,PANEL,focus==j?HOT:PANEL,2);
    label(35,y+40,230,CNM,FG,LEFT,"%s",j?"屏幕亮度":"自动息屏");
    if(!j&&c->idle)label(288,y+40,147,M26,PALE,RIGHT,"%d s",c->idle);
    else label(288,y+40,147,CNL,PALE,RIGHT,"%s",j?light[c->brightness]:"常亮");
 }
 if(resetting){
    label(16,278,448,CNM,PALE,MID,"关闭旧灯组，重置为 CH01 / ID OFF");
    btn(CANCEL,14,308,217,59,"取消",CNM,false);
    btn(OK,240,308,226,59,"确认恢复",CNM,true);
 }else btn(RESET,14,261,452,83,"恢复出厂设置",CNM,false);
 label(26,405,139,M20,SOFT,LEFT,"V24.1");
 if(view.mv>0)label(161,405,132,M20,FG,RIGHT,"%d.%02d V",view.mv/1000,view.mv%1000/10);
 else label(161,405,132,M20,SOFT,RIGHT,"-- V");
 if(view.battery>=0)label(300,405,88,M20,FG,RIGHT,"%d%%",view.battery);
 else label(300,405,88,M20,SOFT,RIGHT,"--");
 battery_icon(403,394);
}
static void render(lv_layer_t *layer){
 canvas=layer;if(!layer)ntarget=0;
 if(view.locked){
   hit(UNLOCK,0,0,480,480);
   rect(216,145,48,60,24,INK,HOT,7);slab(205,177,70,56,11,HOT);
   slab(234,194,12,12,6,INK);slab(237,201,6,16,3,INK);
   label(16,282,448,CNL,FG,MID,"已锁定");label(16,331,448,CNM,SOFT,MID,"长按屏幕或 PWR 解锁");
   canvas=NULL;return;
 }
 const char *help="";
 switch(page){
   case HOME:home_screen();break;
   case PRESETS:preset_screen();help="点按调用   /   长按覆盖保存   /   PWR 返回";break;
   case MENU:menu_screen();help="按键切换   /   长按进入   /   PWR 返回";break;
   case GROUPS:groups_screen();help="点分母换模板   /   点角色切换   /   PWR 返回";break;
   case QUICK:quick_screen();help=adding?"选模板再添加   /   PWR 返回":"点模板直接设置   /   PWR 返回";break;
   case RADIO:wireless_screen();help="灯和引闪器需设为相同频道与 ID";break;
   case USB:usb_screen();help=view.cfg.usb?"等待导入 / 导出 JSON":"串口控制已锁定";break;
   case SYSTEM:system_screen();help="轻点切换   /   PWR 返回";break;
 }
 if(painted.toast){
    if(page==HOME)label(21,456,342,CN,notice_color,LEFT,"%s",notice);
    else label(11,455,458,CN,notice_color,MID,"%s",notice);
 }else if(page!=HOME)label(10,455,460,CN,SOFT,MID,"%s",help);
 canvas=NULL;
}
static int target(int x,int y){
 for(int i=ntarget-1;i>=0;i--){
    Hit h=targets[i];if(x>=h.x&&x<h.x+h.w&&y>=h.y&&y<h.y+h.h)return h.id;
 }
 return NONE;
}
