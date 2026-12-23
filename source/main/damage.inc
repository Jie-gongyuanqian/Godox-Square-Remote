// The cached image is a small description of components, never a framebuffer.
// Invalidation uses the union of the old and new ink including label overhang.
// All coordinates below are panel-relative. The CO5300 wants pixel pairs.
typedef struct {
 Profile c;
 Levels live;
 unsigned solo,selected,focus,edit,log_rev,ink;
 enum Page page;
 bool linked,locked,toast,reset,usb,host,adding,scan;
 int battery,voltage,segments,mark,steps[NGR];
 char text[sizeof notice];
} Image;
static Image painted;
static bool painted_once,changed_pixels;
static void damage(int x,int y,int w,int h){
 lv_area_t a={x&~1,y&~1,(x+w-1)|1,(y+h-1)|1};
 lv_obj_invalidate_area(root,&a);changed_pixels=true;
}
static int textwidth(const char *,const lv_font_t *);
typedef struct {int width,height;const lv_font_t *font;char text[20];} Number;
static Number cache[NGR];
static int previous_level[NGR],previous_layout[NGR];
static Number measure(int p,int n){
 Number a={.font=n>2?M36:M48};
 text_power(a.text,sizeof a.text,p);
 a.width=textwidth(a.text,a.font);
 if(a.width>(n>2?198:n==2?252:428)){
    a.font=n==2?M36:M26;
    a.width=textwidth(a.text,a.font);
 }
 a.height=lv_font_get_line_height(a.font);
 return a;
}
static const Number *number_for(int g,int p,int n){
 if(previous_layout[g]!=n||previous_level[g]!=p){
   previous_layout[g]=n;previous_level[g]=p;cache[g]=measure(p,n);
 }
 return &cache[g];
}
static void home_changes(const Image *a,const Image *b){
 const int n=b->c.n;
 const bool grid=n>2;
 if(a->c.ch!=b->c.ch||a->c.id!=b->c.id)damage(14,12,124,44);
 if(a->c.step!=b->c.step)damage(144,12,80,44);
 if(a->c.hss!=b->c.hss)damage(231,12,65,44);
 if((a->c.n<4)!=(n<4))damage(304,12,43,44);
 if(a->segments!=b->segments)damage(354,24,54,20);
 if(a->c.active!=b->c.active)damage(0,64,480,240);
 else for(int g=0,j=0;g<NGR;g++)if(active(g)){
   int bit=1<<g,x=14+(grid?230*(j%2):0),y=67+121*(grid?j/2:j);
   j++;
   bool on=b->live.on&bit,was=a->live.on&bit;
   bool old_sel=a->linked?was:g==a->selected,new_sel=b->linked?on:g==b->selected;
   bool paused_before=a->solo&&!was&&(a->c.live.on&bit);
   bool paused=b->solo&&!on&&(b->c.live.on&bit);
   bool mode=on!=was||paused!=paused_before;
   int p=b->live.p[g],q=a->live.p[g];
   bool h=on&&b->c.hss&&ext(&b->c,g)&&p==40;
   bool old_h=was&&a->c.hss&&ext(&a->c,g)&&q==40;
   bool hint=(was||paused_before)!=(on||paused)||h!=old_h||a->c.role[g]!=b->c.role[g];
   bool info=h!=old_h||a->steps[g]!=b->steps[g]||profile_code(&a->c,g)!=profile_code(&b->c,g);
   // The changed letter and mode of an unselected SOLO peer fit one strip.
   bool band=grid&&mode&&!old_sel&&!new_sel;
   if(band)damage(x+6,y+10,204,32);
   if(!band&&(mode||old_sel!=new_sel)){
     if(n==2)damage(x,y+2,76,109);else damage(x+6,y+6,43,40);
   }
   if(mode&&!band){
     if(n==2)damage(x+366,y+32,78,48);
     else damage(x+(grid?148:378),y+10,60,32);
   }
   if(n==2){
     if(hint||info)damage(x+76,y+72,271,32);
   }else{
     if(hint)damage(x+55,y+11,(grid?222:452)-121,30);
     if(n==1&&info)damage(x,y+184,452,32);
   }
   if(mode||p!=q){
     Number old=*number_for(g,q,n);
     const Number *next=number_for(g,p,n);
     int w=(old.width>next->width?old.width:next->width)+8;
     int hgt=(old.height>next->height?old.height:next->height)+4;
     int cx=x+(grid?111:n==1?226:212),cy=y+(grid?78:n==1?126:44);
     damage(cx-w/2,cy-hgt/2,w,hgt);
   }
 }
 int i=b->selected;
 bool change_mode=a->linked!=b->linked||((a->live.on^b->live.on)&(b->linked?15:1<<i));
 if(change_mode)damage(122,310,236,58);
 else if(a->selected!=b->selected||a->solo!=b->solo||a->steps[i]!=b->steps[i]){
    if(!b->linked&&(b->live.on&(1<<i))&&a->mark==b->mark)damage(122,312,236,30);
    else damage(122,310,236,58);
 }
 else if(!b->linked&&(b->live.on&(1<<i))&&a->mark!=b->mark){
    int lo=a->mark<b->mark?a->mark:b->mark;
    damage(143+8*lo,340,4+8*abs(a->mark-b->mark),22);
 }
 if(a->linked!=b->linked)damage(14,377,107,59);
 else if(!!a->solo!=!!b->solo)damage(38,390,60,32);
 if(!!a->solo!=!!b->solo)damage(129,377,107,59);
}
static void page_changes(const Image *a,const Image *b){
 bool nav=a->focus!=b->focus;
 bool profile=memcmp(&a->c,&b->c,sizeof b->c);
 switch(b->page){
 case HOME:home_changes(a,b);break;
 case USB:
   if(a->host!=b->host||a->usb!=b->usb)damage(14,75,452,70);
   if(a->c.usb!=b->c.usb){damage(14,155,452,73);damage(10,437,460,38);}
   if(nav||a->log_rev!=b->log_rev)damage(14,277,452,145);
   break;
 case SYSTEM:
   if(nav||a->c.idle!=b->c.idle||a->c.brightness!=b->c.brightness)damage(14,75,452,170);
   if(a->reset!=b->reset)damage(14,258,452,110);
   if(a->voltage!=b->voltage||a->battery!=b->battery)damage(161,388,300,34);
   break;
 case RADIO:
   if(nav||a->c.ch!=b->c.ch)damage(14,76,452,96);
   if(nav||a->c.id!=b->c.id)damage(14,182,452,96);
   if(a->c.hss!=b->c.hss)damage(14,288,222,66);
   if(a->scan!=b->scan)damage(14,365,452,60);
   break;
 case PRESETS:case MENU:
   for(int k=0;k<4;k++){
      bool preset=b->page==PRESETS;
      if((nav&&(a->focus==k||b->focus==k))||
         (preset&&(profile||memcmp(&a->live,&b->live,sizeof b->live))))
         damage(14+230*(k%2),(preset?68:74)+(preset?183:177)*(k/2),222,175);
   }
   break;
 case QUICK:case GROUPS:
   if(nav||profile||a->edit!=b->edit||a->adding!=b->adding)damage(12,68,456,360);
   break;
 }
}
static void invalidate_updates(void){
 Image next={.c=view.cfg,.live=output_levels(),.solo=view.solo,.selected=sel,
   .focus=focus,.edit=edit,.log_rev=view.log_rev,.ink=notice_color,.page=page,
   .linked=linked,.locked=view.locked,.toast=notice_until>now(),.reset=resetting,
   .usb=usb_live,.host=host_until>now(),.adding=adding,.scan=scanning(),
   .battery=view.battery,.voltage=view.mv/10,
   .segments=view.battery<0?-1:(view.battery+19)/20};
 if(next.toast)memcpy(next.text,notice,sizeof notice);
 for(int i=0;i<NGR;i++)next.steps[i]=effective_step(i);
 int cap=limit(&view.cfg,sel);
 next.mark=(24*(cap-next.live.p[sel])+cap/2)/cap;
 changed_pixels=false;
 if(!painted_once||page!=painted.page||view.locked!=painted.locked){
    lv_obj_invalidate(root);changed_pixels=true;
 }else if(!view.locked){
    page_changes(&painted,&next);
    if(next.toast!=painted.toast||(next.toast&&(painted.ink!=next.ink||strcmp(painted.text,next.text)))||
       (page==HOME&&!next.toast&&(next.solo!=painted.solo||next.selected!=painted.selected)))
    {
       if(page==HOME){
          int before=painted.toast?textwidth(painted.text,CN):256;
          int after=next.toast?textwidth(next.text,CN):256;
          int w=(before>after?before:after)+6;
          damage(20,446,w<344?w:344,24);
       }else damage(10,440,460,32);
    }
 }
 painted=next;painted_once=true;
 if(changed_pixels)lv_timer_ready(lv_display_get_refr_timer(lv_display_get_default()));
}
