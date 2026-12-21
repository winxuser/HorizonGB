#include "internal.h"
static uint8_t joyp(Hgb *g){
 uint8_t s=R(g,0xff00)&0x30,v=15;
 if(!(s&16))v&=~(g->joy&15);
 if(!(s&32))v&=~(g->joy>>4);
 return 0xc0|s|v;
}
void hgb_set_keys(Hgb *g,uint8_t keys){uint8_t old=joyp(g),prev=g->joy;g->joy=keys;if((old&~joyp(g)&15))IRQ(g,4);if(keys&~prev)g->cpu.stop=false;}
bool hgb_timer_input(const Hgb *g){static const uint8_t bits[]={9,3,5,7};return (R(g,0xff07)&4)&&((g->div>>bits[R(g,0xff07)&3])&1);}
void hgb_timer_edge(Hgb *g,bool old){if(old&&!hgb_timer_input(g)&&!g->timer_delay){if(++R(g,0xff05)==0)g->timer_delay=4;}}
static unsigned wb(Hgb *g){unsigned b=R(g,0xff70)&7;return g->cgb_mode&&b?b:1;}
static unsigned vb(Hgb *g){return g->cgb_mode?(R(g,0xff4f)&1):0;}
static bool color_regs(Hgb *g){return g->cgb_mode||(g->model==HGB_CGB&&g->boot_active);}
uint8_t hgb_bus_read(Hgb *g,uint16_t a,bool cpu){
 // Only ROM, work RAM and high RAM are stable during a polling loop.
 if(g->observing_loop && a>=0x8000 && !(a>=0xc000 && a<0xe000) &&
    !(a>=0xff80 && a<0xffff)) g->observing_loop=false;
 if(cpu&&g->dma_active&&a<0xff80&&a!=0xff46)return 0xff;
 if(a<0x8000){
  if(g->boot_active&&(a<0x100||(g->boot_size==2304&&a>=0x200&&a<0x900)))return g->boot[a];
  return hgb_cart_read(g,a);
 }
 if(a<0xa000){if(cpu&&g->ppu.mode==3)return 0xff;return g->vram[vb(g)][a-0x8000];}
 if(a<0xc000)return hgb_cart_read(g,a);
 if(a<0xd000)return g->wram[0][a-0xc000];
 if(a<0xe000)return g->wram[wb(g)][a-0xd000];
 if(a<0xfe00)return hgb_bus_read(g,a-0x2000,false);
 if(a<0xfea0){if(cpu&&(g->dma_active||g->ppu.mode>=2))return 0xff;return g->oam[a-0xfe00];}
 if(a<0xff00)return 0xff;
 if(a>=0xff80)return a==0xffff?g->ie:g->hram[a-0xff80];
 if(a>=0xff10&&a<=0xff3f){hgb_sync_audio(g);return hgb_apu_read(g,a);}
 switch(a){
 case 0xff00:return joyp(g);
 case 0xff02:return R(g,a)|(g->cgb_mode?0x7c:0x7e);
 case 0xff04:return g->div>>8;
 case 0xff07:return R(g,a)|0xf8;
 case 0xff0f:return R(g,a)|0xe0;
 case 0xff41:return 0x80|(R(g,a)&0x78)|(g->ppu.ly==R(g,0xff45)?4:0)|g->ppu.mode;
 case 0xff44:return g->ppu.ly==153&&g->ppu.dot>=4?0:g->ppu.ly;
 case 0xff4d:return g->cgb_mode?0x7e|(g->double_speed?128:0)|(R(g,a)&1):0xff;
 case 0xff4f:return color_regs(g)?0xfe|vb(g):0xff;
 case 0xff50:return g->boot_active?0:0xff;
 case 0xff51:case 0xff52:case 0xff53:case 0xff54:return g->cgb_mode?R(g,a):0xff;
 case 0xff55:return g->cgb_mode?(g->hdma_blocks?(g->hdma_active?0:128)|(g->hdma_blocks-1):0xff):0xff;
 case 0xff68:case 0xff6a:return color_regs(g)?R(g,a)|0x40:0xff;
 case 0xff69:case 0xff6b:return color_regs(g)&&(!cpu||g->ppu.mode!=3)?(a==0xff69?g->bgpal:g->objpal)[R(g,a-1)&63]:0xff;
 case 0xff6c:return color_regs(g)?R(g,a)|0xfe:0xff;
 case 0xff70:return g->cgb_mode?0xf8|(R(g,a)&7):0xff;
 default:return R(g,a);
 }
}
void hgb_hdma_block(Hgb *g){
 if(!g->hdma_blocks){g->hdma_active=false;return;}
 for(int i=0;i<16;i++){uint8_t v=hgb_bus_read(g,g->hdma_src++,false);g->vram[vb(g)][g->hdma_dst&8191]=v;g->hdma_dst=(g->hdma_dst+1)&8191;}
 R(g,0xff51)=g->hdma_src>>8;R(g,0xff52)=g->hdma_src&0xf0;R(g,0xff53)=g->hdma_dst>>8;R(g,0xff54)=g->hdma_dst&0xf0;
 if(!--g->hdma_blocks)g->hdma_active=false;
 g->stall+=g->double_speed?64:32;
}
void hgb_bus_write(Hgb *g,uint16_t a,uint8_t v,bool cpu){
 // High RAM and ROM bank changes are checked against entry snapshots.
 // DMG work RAM is checked by wr() before it reaches the bus.
 if(g->observing_loop && !(a>=0xff80 && a<0xffff) &&
    !(a>=0x2000 && a<0x4000 && (g->cart.mapper==HGB_MBC3 ||
                                g->cart.mapper==HGB_MBC1)))
     g->observing_loop=false;
 if(cpu&&g->dma_active&&a<0xff80&&a!=0xff46)return;
 if(a<0x8000){hgb_cart_write(g,a,v);return;}
 if(a<0xa000){if(!cpu||g->ppu.mode!=3)g->vram[vb(g)][a-0x8000]=v;return;}
 if(a<0xc000){hgb_cart_write(g,a,v);return;}
 if(a<0xd000){g->wram[0][a-0xc000]=v;return;}
 if(a<0xe000){g->wram[wb(g)][a-0xd000]=v;return;}
 if(a<0xfe00){hgb_bus_write(g,a-0x2000,v,false);return;}
 if(a<0xfea0){if(!cpu||(!g->dma_active&&g->ppu.mode<2))g->oam[a-0xfe00]=v;return;}
 if(a<0xff00)return;
 if(a>=0xff80){if(a==0xffff)g->ie=v;else g->hram[a-0xff80]=v;return;}
 if(a>=0xff10&&a<=0xff3f){hgb_sync_audio(g);hgb_apu_write(g,a,v);return;}
 switch(a){
 case 0xff00:{uint8_t old=joyp(g);R(g,a)=v&48;if(old&~joyp(g)&15)IRQ(g,4);break;}
 case 0xff02:R(g,a)=v&(g->cgb_mode?0x83:0x81);if(v&128){g->serial_bits=0;g->serial_ticks=0;}break;
 case 0xff04:{hgb_sync_audio(g);bool old=hgb_timer_input(g);bool sound=g->div&(g->double_speed?0x2000:0x1000);g->div=0;hgb_timer_edge(g,old);if(sound)hgb_apu_seq(g);break;}
 case 0xff05:R(g,a)=v;g->timer_delay=0;break;
 case 0xff06:R(g,a)=v;break;
 case 0xff07:{bool old=hgb_timer_input(g);R(g,a)=v&7;hgb_timer_edge(g,old);break;}
 case 0xff0f:R(g,a)=v&31;break;
 case 0xff40:{bool was=R(g,a)&128;R(g,a)=v;if(was&&!(v&128)){g->ppu.dot=0;g->ppu.ly=0;g->ppu.mode=0;g->ppu.window_line=0;for(unsigned i=0;i<160*144;i++)g->ppu.pixels[i]=0x7fff;}else if(!was&&(v&128)){g->ppu.dot=0;g->ppu.ly=0;g->ppu.mode=2;}hgb_stat(g);break;}
 case 0xff41:R(g,a)=v&0x78;hgb_stat(g);break;
 case 0xff44:break;
 case 0xff45:R(g,a)=v;hgb_stat(g);break;
 case 0xff46:R(g,a)=v;g->dma_page=v;g->dma_index=0;g->dma_ticks=0;g->dma_active=true;break;
 case 0xff4c:if(g->boot_active&&g->model==HGB_CGB)R(g,a)=v;break;
 case 0xff4d:if(g->cgb_mode)R(g,a)=v&1;break;
 case 0xff4f:if(color_regs(g))R(g,a)=v&1;break;
 case 0xff50:if(v&&g->boot_active){g->boot_active=false;if(g->model==HGB_CGB&&!(g->cart.rom[0x143]&0x80)){g->cgb_mode=false;g->double_speed=false;}}break;
 case 0xff51:case 0xff52:case 0xff53:case 0xff54:if(g->cgb_mode&&!g->hdma_active)R(g,a)=v;break;
 case 0xff55:if(g->cgb_mode){
  if(g->hdma_active&&!(v&128)){g->hdma_active=false;break;}
  g->hdma_src=(R(g,0xff51)<<8)|(R(g,0xff52)&0xf0);g->hdma_dst=((R(g,0xff53)&31)<<8)|(R(g,0xff54)&0xf0);g->hdma_blocks=(v&127)+1;g->hdma_active=true;
  if(!(v&128)||!(R(g,0xff40)&128)){while(g->hdma_blocks)hgb_hdma_block(g);}
  else if(g->ppu.mode==0&&g->ppu.ly<144)hgb_hdma_block(g);
 }break;
 case 0xff68:case 0xff6a:if(color_regs(g))R(g,a)=v&0xbf;break;
 case 0xff69:case 0xff6b:if(color_regs(g)){
  uint8_t *index=&R(g,a-1);if(!cpu||g->ppu.mode!=3)(a==0xff69?g->bgpal:g->objpal)[*index&63]=v;
  if(*index&128)*index=128|((*index+1)&63);
 }break;
 case 0xff6c:if(color_regs(g))R(g,a)=v&1;break;
 case 0xff70:if(g->cgb_mode)R(g,a)=v&7;break;
 default:R(g,a)=v;break;
 }
}
uint8_t hgb_peek(Hgb *g,uint16_t a){return hgb_bus_read(g,a,false);}
uint8_t hgb_read(Hgb *g,uint16_t a){return hgb_bus_read(g,a,true);}
void hgb_write(Hgb *g,uint16_t a,uint8_t v){hgb_bus_write(g,a,v,true);}
// Number of dots before the next LCD event, excluding its triggering dot.
static inline unsigned quiet_lcd(const HgbPpu *p){
    if(p->ly < 144){
        if(p->dot < 80) return 79 - p->dot;
        if(p->dot < 252) return 251 - p->dot;
    }
    return 455 - p->dot;
}

// The CPU cannot observe intermediate modes while halted or polling LY
// with STAT interrupts masked. Still perform mode changes in order, including
// pixel output and STAT edge detection. Never batch across HBlank DMA.
static inline void advance_lcd(Hgb *g,unsigned dots){
    HgbPpu *p=&g->ppu;
    unsigned end=p->dot+dots;
    if(p->ly<144){
        if(p->dot<80 && end>=80){
            p->dot=79;
            hgb_ppu_tick(g);
        }
        if(p->dot<252 && end>=252){
            p->dot=251;
            hgb_ppu_tick(g);
        }
    }
    p->dot=end;
}

// Bound each span by the next observable timing event.
static inline bool quiet_cycles(Hgb *g, unsigned limit, bool halted, unsigned quantum){
    static const unsigned masks[] = {1023,15,63,255};
    if(g->dma_active || g->timer_delay || (R(g,0xff02)&0x81)==0x81)
        return false;
    unsigned shift = g->double_speed;
    unsigned mask = shift ? 16383u : 8191u;
    unsigned tac = R(g,0xff07);
    if(tac & 4) mask = masks[tac & 3]; // timer period divides sequencer period
    unsigned available = mask - (g->div & mask);
    unsigned cycles = 4;
    if(halted){
        cycles = limit << shift;
        if(cycles > available) cycles = available;
    }else if(available < 4) return false;

    unsigned dots = cycles >> shift;
    bool lcd = (R(g,0xff40)&128)!=0;
    if(lcd){
        bool stable_ly = halted && !(g->ie & 2) && !g->hdma_active;
        unsigned room = stable_ly ? 455u-g->ppu.dot : quiet_lcd(&g->ppu);
        if(dots > room){
            if(!halted) return false;
            dots = room;
        }
    }
    if(halted){
        cycles = dots << shift;
        cycles -= cycles % quantum;
        if(!cycles) return false;
        dots = cycles >> shift;
    }
    if(g->cart.rtc){
        if(g->cart.rtc_ticks >= HGB_CLOCK-dots) return false;
        g->cart.rtc_ticks += dots;
    }
    g->tcycles += cycles;
    g->div += cycles;
    g->dots += dots;
    if(lcd){
        if(halted) advance_lcd(g,dots);
        else g->ppu.dot += dots;
    }
    g->apu.pending_dots += dots;
    if(g->apu.pending_dots >= 512) hgb_sync_audio(g);
    return true;
}

// Reserve only cycles with no observable side effects. No LCD mode change,
// divider event, DMA or serial activity is allowed in an active CPU batch.
// IO accesses, speed changes and public API returns commit it immediately.
void hgb_flush_cpu(Hgb *g){
    unsigned cycles = 4u*g->pending_mcycles;
    g->pending_mcycles=g->safe_mcycles=0;
    if(!cycles) return;
    g->tcycles+=cycles;
    g->div+=cycles;
    g->dots+=cycles;
    if(R(g,0xff40)&128) g->ppu.dot+=cycles;
    g->apu.pending_dots+=cycles;
    if(g->apu.pending_dots>=512) hgb_sync_audio(g);
}

void hgb_begin_cycle(Hgb *g){
    static const unsigned masks[]={1023,15,63,255};
    hgb_flush_cpu(g);
    if(!g->double_speed && !g->cart.rtc && !g->dma_active &&
       !g->timer_delay && (R(g,0xff02)&0x81)!=0x81){
        unsigned tac=R(g,0xff07);
        unsigned mask=(tac&4)?masks[tac&3]:8191;
        unsigned room=mask-(g->div&mask);
        if(R(g,0xff40)&128){
            unsigned lcd=quiet_lcd(&g->ppu);
            if(lcd<room) room=lcd;
        }
        if(room>=4){
            g->safe_mcycles=room>1020?255:room/4;
            g->pending_mcycles=1;
            return;
        }
    }
    hgb_tick(g,4);
}

bool hgb_idle_span(Hgb *g,unsigned remaining){
    return quiet_cycles(g,remaining,true,4);
}

bool hgb_poll_span(Hgb *g,unsigned remaining,unsigned cycles){
    // Both recognized loop lengths are constants. Avoid runtime division on ARM11.
    return cycles==28 ? quiet_cycles(g,remaining,true,28)
                      : quiet_cycles(g,remaining,true,32);
}

void hgb_tick(Hgb *g, unsigned cycles)
{
    if (cycles == 4 && quiet_cycles(g,0,false,4))
        return;
    static const unsigned timer_masks[] = {
        0x03ff,
        0x000f,
        0x003f,
        0x00ff
    };

    hgb_sync_audio(g);
    while (cycles--) {
        g->tcycles++;

        // Timer overflow and reload
        if (g->timer_delay && !--g->timer_delay) {
            R(g, 0xff05) = R(g, 0xff06);
            IRQ(g, 2);
        }

        // Advance the divider
        g->div++;

        // Detect timer falling edges directly
        unsigned tac = R(g, 0xff07);

        if ((tac & 4) &&
            !(g->div & timer_masks[tac & 3]) &&
            !g->timer_delay) {

            if (++R(g, 0xff05) == 0)
                g->timer_delay = 4;
            }

            // APU frame sequencer
            unsigned sound_mask = g->double_speed
            ? 0x3fff
            : 0x1fff;

            if (!(g->div & sound_mask))
                hgb_apu_seq(g);

        // OAM DMA
        if (g->dma_active && ++g->dma_ticks == 4) {
            g->dma_ticks = 0;

            g->oam[g->dma_index] = hgb_bus_read(
                g,
                (g->dma_page << 8) | g->dma_index,
                                                false
            );

            if (++g->dma_index == 160)
                g->dma_active = false;
        }

        // Serial communication
        unsigned sc = R(g, 0xff02);

        if ((sc & 0x81) == 0x81) {
            unsigned period =
            (g->cgb_mode && (sc & 2))
            ? 16 : 512;

            if (++g->serial_ticks >= period) {
                g->serial_ticks = 0;

                if (++g->serial_bits == 8) {
                    if (g->serial_out)
                        g->serial_out(
                            R(g, 0xff01),
                                      g->serial_user
                        );

                    R(g, 0xff01) = 0xff;
                    R(g, 0xff02) &= ~128;

                    IRQ(g, 3);
                }
            }
        }

        // CGB double-speed handling
        if (g->double_speed &&
            ((g->speed_phase ^= 1) != 0))
            continue;

        // Advance video and audio
        g->dots++;

        hgb_ppu_tick(g);
        hgb_apu_tick(g);

        // Cartridge real-time clock
        if (g->cart.rtc &&
            ++g->cart.rtc_ticks == HGB_CLOCK) {

            g->cart.rtc_ticks = 0;
        hgb_rtc_second(&g->cart);
            }
    }
}
