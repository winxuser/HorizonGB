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
int main(void){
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
