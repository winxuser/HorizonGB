// Compare frame scheduling with explicit single-cycle clocks during HALT.
#include "../source/core/internal.h"
#include <assert.h>

static Hgb batched, reference;
int main(void){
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
