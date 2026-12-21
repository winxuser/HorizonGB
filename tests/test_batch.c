// Compare frame scheduling with explicit single-cycle clocks during HALT.
#include "../source/core/internal.h"
#include <assert.h>

static Hgb batched, reference;
// Exercise deferred CPU clocks across memory traffic, LCD events, DIV
// reads, audio writes and timer interrupts. Compare with a public step at
// every instruction boundary, including complete audio and video outputs.
static void test_active(void){
    static uint8_t rom[32768];
    const uint8_t loop[]={
        0x21,0x00,0xc0, 0x34,0x7e,0x47,0x3c,0x77,0x80,
        0xe0,0x24, 0xf0,0x04, 0xea,0x00,0x80, 0xf0,0x44,
        0xe0,0x43, 0xc3,0x00,0x01
    };
    memcpy(rom+0x100,loop,sizeof loop);
    rom[0x40]=rom[0x48]=rom[0x50]=0xd9;
    for(unsigned i=0;i<64;i++){
        Hgb *g=&batched;
        hgb_init(g);
        g->model=HGB_DMG;
        g->cart.rom=rom;
        g->cart.rom_size=sizeof rom;
        hgb_reset(g,false);
        g->div=997*i;
        g->ppu.dot=(19*i)%456;
        g->ppu.ly=7*i%154;
        g->ie=7;
        g->cpu.ime=true;
        R(g,0xff0f)=0;
        R(g,0xff41)=(i&8)?0x28:0;
        R(g,0xff07)=i&7;
        R(g,0xff05)=255;
        if(i&16) hgb_write(g,0xff40,0);
        if(i&32) hgb_write(g,0xff02,0x81);
        reference=*g;
        hgb_run_frame(g);
        while(reference.dots<HGB_FRAME_DOTS) hgb_step(&reference);
        assert(!g->cpu.locked && !g->pending_mcycles && !g->safe_mcycles);
        assert(memcmp(g,&reference,sizeof *g)==0);
    }
    puts("PASS: 64 active CPU frames matched instruction stepping");
}
// Verify VBlank wakeup, changing counters, volatile reads and bank switching
// against execution that never collapses a repeated instruction sequence.
static void test_flag_waits(void){
    static uint8_t rom[65536];
    static const uint8_t loops[][16]={
        {0xfa,0x00,0xc0,0xa7,0x00,0x00,0x28,0xf8,0x76},
        {0x21,0x00,0xc0,0x34,0xaf,0x00,0x18,0xf8},
        {0x21,0x88,0xff,0x35,0xaf,0x00,0x18,0xf8},
        {0xf0,0x44,0xfe,0x4d,0x00,0x00,0x20,0xf8,0x76},
        {0xf0,0x04,0xfe,0x80,0x00,0x00,0x20,0xf8,0x76},
        {0x3e,2,0xea,0x00,0x20,0x3e,1,0xea,0x00,0x20,0x18,0xf4},
        {0x3e,4,0xe0,0x88,0xaf,0xe0,0x88,0x18,0xf7},
        {0xf0,0x88,0x3c,0xe0,0x88,0xaf,0x18,0xf8}
    };
    // VBlank handler sets the work RAM flag and returns.
    const uint8_t isr[]={0x3e,1,0xea,0,0xc0,0xd9};
    memcpy(rom+0x40,isr,sizeof isr);
    for(unsigned i=0;i<64;i++){
        memcpy(rom+0x100,loops[i%8],16);
        Hgb *g=&batched;
        hgb_init(g);
        g->model=HGB_DMG;
        g->cart.rom=rom;
        g->cart.rom_size=sizeof rom;
        g->cart.mapper=HGB_MBC3;
        hgb_reset(g,false);
        g->ie=1;
        g->cpu.ime=true;
        R(g,0xff0f)=0;
        g->div=i*67;
        g->ppu.ly=i%32;
        g->ppu.dot=i*7;
        if(i&32) R(g,0xff07)=5;
        reference=*g;
        hgb_run_frame(g);
        while(reference.dots<HGB_FRAME_DOTS) hgb_step(&reference);
        assert(!g->cpu.locked && !g->observing_loop);
        assert(memcmp(g,&reference,sizeof *g)==0);
    }
    puts("PASS: 64 flag and counter loops matched instruction stepping");
}
int main(void){
    test_flag_waits();
    test_active();
    for(unsigned i=0;i<128;i++){
        Hgb *g=&batched;
        hgb_init(g);
        g->model=HGB_CGB;
        hgb_reset(g,false);
        g->cgb_mode=true;
        g->cpu.halt=true;
        g->ie=0;
        g->double_speed=i&1;
        g->speed_phase=(i>>1)&1;
        g->cart.rtc=true;
        g->cart.rtc_ticks=HGB_CLOCK-1-i*17;
        g->div=i*127;
        g->ppu.dot=i*23%456;
        g->ppu.ly=i*29%154;
        R(g,0xff07)=(i>>2)&7;
        R(g,0xff05)=254;
        R(g,0xff06)=137;
        if(i&32) hgb_write(g,0xff02,0x83);
        if(i&64) hgb_write(g,0xff46,0xc0);
        hgb_write(g,0xff12,0xf3);
        hgb_write(g,0xff13,i);
        hgb_write(g,0xff14,0x85);
        reference=*g;
        hgb_run_frame(g);
        for(unsigned t=0;t<(HGB_FRAME_DOTS<<g->double_speed);t++)
            hgb_tick(&reference,1);
        assert(memcmp(g,&reference,sizeof *g)==0);
    }
    puts("PASS: 128 HALT frames matched individual CPU clocks");
}
