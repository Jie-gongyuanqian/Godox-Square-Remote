#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static i2c_master_dev_handle_t pmu;
static bool pmu_read(uint8_t reg,uint8_t *value){
 return pmu&&i2c_master_transmit_receive(pmu,&reg,1,value,1,20)==ESP_OK;
}
static bool pmu_write(uint8_t reg,uint8_t v){
 uint8_t b[]={reg,v};return pmu&&i2c_master_transmit(pmu,b,2,20)==ESP_OK;
}
static void init_keys(void){
 gpio_config_t input={.pin_bit_mask=(1ULL<<0)|(1ULL<<18),.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};
 gpio_config(&input);
 i2c_device_config_t cfg={.dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=0x34,.scl_speed_hz=100000};
 if(i2c_master_bus_add_device(bsp_i2c_get_handle(),&cfg,&pmu)!=ESP_OK)pmu=NULL;
 uint8_t id,en;
 if(pmu_read(3,&id)&&id==0x4a&&pmu_read(0x41,&en)&&pmu_write(0x49,12)&&pmu_write(0x41,en|12))
  {
    uint8_t ctrl=0;
    if(pmu_read(0x30,&ctrl)&&!(ctrl&1))pmu_write(0x30,ctrl|1);
    printf("@KEYS AXP ready\n");
  }
 else {pmu=NULL;printf("@KEYS PWR unavailable\n");}
}
static void tick(lv_timer_t *timer){
 (void)timer;
 static int64_t poll,irq_poll;
 uint8_t irq=0,pc,st;
 if(now()>=irq_poll){
   irq_poll=now()+20000;
   if(pmu_read(0x49,&irq)&&(irq&12)){
     irq&=12;
     if(!pmu_write(0x49,irq))irq=0;
   }else irq=0;
 }
 if(now()>=poll){
   int b=pmu_read(0,&st)&&(st&8)&&pmu_read(0xa4,&pc)&&pc<=100?pc:-1;
   uint8_t reg=0x34,adc[2];int mv=-1;
   if(b>=0&&i2c_master_transmit_receive(pmu,&reg,1,adc,2,20)==ESP_OK){
      int num=((adc[0]&31)<<8)|adc[1];
      if(num>=2300&&num<=4800)mv=num;
   }
   v24_battery(b,mv);poll=now()+5000000;
 }
 static int64_t seen_usb;
 if(usb_serial_jtag_is_connected())seen_usb=now();
 bool connected=seen_usb&&now()-seen_usb<700000;
 if(usb_live!=connected){usb_live=connected;if(page==USB)paint();}
 unsigned was=view.cfg.brightness;
 refresh();
 if(was!=view.cfg.brightness&&!asleep){
    const int b[]={24,56,90};bsp_display_brightness_set(b[view.cfg.brightness]);
 }
 unsigned k=(!gpio_get_level(0))|((!gpio_get_level(18))<<1);
 if(irq||k)lv_display_trigger_activity(NULL);
 if(irq)printf("@PWR mask=%u locked=%d sleep=%d\n",irq,view.locked,asleep);
#if TRACE_ON
 if(timer)perf_ui=xTaskGetCurrentTaskHandle();
#if BENCH_INPUT
 bench_input(&k);
#endif
 if(held&&k!=held&&fast_seen)TRACE("up",held_target,sel,linked,0);
 perf_holding=!!k;
#endif
 if(k)v24_hold(true);
 keys(k,irq);
 if(!k&&!finish)v24_hold(false);
 // A command preview arrives on CPU0. Fetch it next tick, then back off.
 static unsigned interval;
 unsigned period=pending?1:(asleep?18:held||touching?4:8);
 if(timer&&period!=interval){interval=period;lv_timer_set_period(timer,period);}
 uint32_t idle=lv_display_get_inactive_time(NULL);
 if(asleep&&idle<100)wake();
 if(view.cfg.idle&&!asleep&&!touching&&!key_active()&&!pending&&!view.busy&&!scanning()&&idle>=view.cfg.idle*1000u&&now()-last_activity>=view.cfg.idle*1000000LL){
   asleep=1;resetting=false;bsp_display_brightness_set(0);printf("@IDLE blank\n");
 }
}
void panel_start(void){
 bsp_display_cfg_t cfg={
   .lv_adapter_cfg=ESP_LV_ADAPTER_DEFAULT_CONFIG(),
   .rotation=ESP_LV_ADAPTER_ROTATE_0,.tear_avoid_mode=ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE,
   .touch_flags={.swap_xy=1,.mirror_x=0,.mirror_y=1}};
 cfg.lv_adapter_cfg.task_core_id=1;
 cfg.lv_adapter_cfg.task_priority=7;
 if(!bsp_display_start_with_config(&cfg)||!bsp_display_lock(-1)){printf("@PANEL init-failed\n");return;}
 v24_get(&view);
 build_ui();
 // 首帧通过 SPI 传输后再恢复用户亮度；50 ms 为启动显示余量
 lv_refr_now(lv_display_get_default());
 vTaskDelay(pdMS_TO_TICKS(50));
 const int b[]={24,56,90};bsp_display_brightness_set(b[view.cfg.brightness]);
 init_keys();last_activity=now();wake_until=now()+1300000;
 lv_timer_set_period(lv_display_get_refr_timer(lv_display_get_default()),6);
 for(lv_indev_t *i=lv_indev_get_next(NULL);i;i=lv_indev_get_next(i)){
    lv_indev_set_long_press_time(i,950);
    lv_timer_t *read=lv_indev_get_read_timer(i);
    if(read)lv_timer_set_period(read,12);
 }
#if TRACE_ON
 lv_display_add_event_cb(lv_display_get_default(),perf_display,LV_EVENT_ALL,NULL);
#endif
 tick(NULL);lv_timer_create(tick,4,NULL);
 bsp_display_unlock();printf("@PANEL V24.1 ready groups=%d idle=%d\n",view.cfg.n,view.cfg.idle);
}
