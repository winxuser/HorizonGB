#ifndef HGB_INTERNAL_H
#define HGB_INTERNAL_H
#include "hgb.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#define IO(a) ((a)-0xff00)
#define R(g,a) ((g)->io[IO(a)])
#define IRQ(g,n) (R(g,0xff0f)|=(1u<<(n)))
void hgb_tick(Hgb *g,unsigned cycles);
void hgb_ppu_tick(Hgb *g);
void hgb_stat(Hgb *g);
void hgb_draw_line(Hgb *g);
void hgb_apu_tick(Hgb *g);
void hgb_apu_advance(Hgb *g, unsigned dots);
// Drain deferred channel clocks before audio-visible side effects.
static inline void hgb_sync_audio(Hgb *g){
    unsigned n = g->apu.pending_dots;
    if(n){
        g->apu.pending_dots = 0;
        hgb_apu_advance(g,n);
    }
}
void hgb_cpu_step(Hgb *g);
void hgb_flush_cpu(Hgb *g);
void hgb_begin_cycle(Hgb *g);
bool hgb_poll_span(Hgb *g,unsigned remaining,unsigned cycles);
void hgb_repeat_ly(Hgb *g,unsigned remaining,unsigned length);
bool hgb_idle_span(Hgb *g,unsigned remaining);
void hgb_apu_write(Hgb *g,uint16_t a,uint8_t v);
uint8_t hgb_apu_read(Hgb *g,uint16_t a);
void hgb_apu_seq(Hgb *g);
void hgb_hdma_block(Hgb *g);
void hgb_timer_edge(Hgb *g,bool old);
bool hgb_timer_input(const Hgb *g);
uint8_t hgb_cart_read(Hgb *g,uint16_t a);
void hgb_cart_write(Hgb *g,uint16_t a,uint8_t v);
void hgb_rtc_second(HgbCart *c);
void hgb_rtc_sync(HgbCart *c);
bool hgb_cart_load(Hgb *g,const uint8_t *rom,size_t size);
uint8_t hgb_bus_read(Hgb *g,uint16_t a,bool cpu);
void hgb_bus_write(Hgb *g,uint16_t a,uint8_t v,bool cpu);
#endif
