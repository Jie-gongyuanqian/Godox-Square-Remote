#pragma once
// Default release has no timer probes, extra task or bench inputs.
#ifndef PERF_LOG
#define PERF_LOG 0
#endif
#ifndef BENCH_INPUT
#define BENCH_INPUT 0
#endif
#if PERF_LOG && !defined(STUDIO_SIM)
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_heap_caps.h"
void perf_event(const char *tag,int a,int b,int c,int d);
void perf_memory(void);
extern TaskHandle_t perf_ui,perf_io,perf_rf,perf_owner,perf_dsp;
extern volatile int perf_holding,perf_nvs_hold,perf_merge;
#define TRACE(tag,a,b,c,d) perf_event(tag,(int)(a),(int)(b),(int)(c),(int)(d))
#define TRACE_ON 1
#else
#define TRACE(tag,a,b,c,d) ((void)0)
#define TRACE_ON 0
#endif
#if BENCH_INPUT && TRACE_ON
extern volatile int bp_action,bp_delay;
#endif
