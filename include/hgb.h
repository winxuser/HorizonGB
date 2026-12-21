#ifndef HGB_H
#define HGB_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#define HGB_WIDTH 160
#define HGB_HEIGHT 144
#define HGB_CLOCK 4194304u
#define HGB_FRAME_DOTS 70224u
#define HGB_AUDIO_RATE 32768
#define HGB_AUDIO_CAP 8192
typedef enum { HGB_AUTO, HGB_DMG, HGB_CGB } HgbModel;
typedef enum { HGB_BOOT_PREFER, HGB_BOOT_REQUIRE, HGB_BOOT_SKIP } HgbBoot;
typedef enum { HGB_ROM, HGB_MBC1, HGB_MBC2, HGB_MBC3, HGB_MBC5 } HgbMapper;
enum { HGB_RIGHT=1, HGB_LEFT=2, HGB_UP=4, HGB_DOWN=8, HGB_A=16, HGB_B=32, HGB_SELECT=64, HGB_START=128 };
typedef struct {
 uint8_t a,f,b,c,d,e,h,l;
 uint16_t sp,pc;
 bool ime,halt,stop,halt_bug,locked;
 uint8_t ei_delay;
} HgbCpu;
typedef struct {
 uint8_t *rom,*ram;
 size_t rom_size,ram_size;
 HgbMapper mapper;
 bool battery,rtc,rumble,ram_enable,dirty;
 uint16_t bank;
 uint8_t high,mode,ram_bank,latch_prev;
 uint8_t rtc_reg[5],rtc_latched[5];
 bool latched;
 uint32_t rtc_ticks;
 uint64_t rtc_epoch;
 char title[17];
 uint32_t crc;
} HgbCart;
typedef struct {
 uint16_t dot;
 uint8_t ly,mode,window_line;
 bool stat_line;
 uint64_t frames;
 uint16_t pixels[HGB_WIDTH*HGB_HEIGHT]; // RGB555, red in low bits
} HgbPpu;
typedef struct {
 bool on;
 uint16_t length,period;
 uint32_t counter;
 uint8_t phase,volume,env_timer;
 uint16_t lfsr;
 uint8_t sweep_timer;
 uint16_t sweep_shadow;
 bool sweep_enabled,sweep_neg_used;
} HgbChannel;
typedef struct {
 HgbChannel ch[4];
 uint8_t step;
 uint16_t pending_dots; // Previously unused seq_counter, zero at public boundaries
 uint8_t sample_counter;
 int16_t audio[HGB_AUDIO_CAP*2];
 unsigned wr,rd;
} HgbApu;
typedef struct {
 HgbCpu cpu;
 // Internal machine cycles between observable events. Zero at API boundaries.
 uint8_t pending_mcycles, safe_mcycles;
 bool observing_loop; // transient, never part of a public step
 HgbCart cart;
 HgbPpu ppu;
 HgbApu apu;
 HgbModel model;
 bool cgb_mode,boot_active,double_speed;
 uint8_t boot[2304];
 size_t boot_size;
 uint8_t vram[2][8192],wram[8][4096],oam[160],hram[127],io[128],ie;
 uint8_t bgpal[64],objpal[64];
 uint16_t div;
 uint8_t timer_delay,joy,serial_bits;
 uint16_t serial_ticks;
 uint8_t dma_page,dma_index,dma_ticks;
 bool dma_active,hdma_active;
 uint16_t hdma_src,hdma_dst;
 uint8_t hdma_blocks;
 unsigned stall;
 uint64_t tcycles,dots;
 uint8_t speed_phase;
 char error[192];
 void (*serial_out)(uint8_t,void *);
 void *serial_user;
} Hgb;
void hgb_init(Hgb *g);
void hgb_destroy(Hgb *g);
bool hgb_load(Hgb *g,const char *rom_path,HgbModel model,HgbBoot boot,const char *dmg,const char *cgb);
bool hgb_load_bytes(Hgb *g,const uint8_t *rom,size_t size,HgbModel model,const uint8_t *boot,size_t boot_size);
void hgb_reset(Hgb *g,bool use_boot);
void hgb_set_keys(Hgb *g,uint8_t keys);
unsigned hgb_step(Hgb *g);
void hgb_run_frame(Hgb *g);
uint8_t hgb_read(Hgb *g,uint16_t addr);
void hgb_write(Hgb *g,uint16_t addr,uint8_t value);
uint8_t hgb_peek(Hgb *g,uint16_t addr);
bool hgb_load_save(Hgb *g,const char *path);
bool hgb_save(Hgb *g,const char *path);
bool hgb_save_state(Hgb *g,const char *path);
bool hgb_load_state(Hgb *g,const char *path);
unsigned hgb_audio_read(Hgb *g,int16_t *samples,unsigned frames);
uint32_t hgb_crc32(const void *data,size_t size);
#endif
