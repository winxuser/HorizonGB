#include "internal.h"
void hgb_init(Hgb *g){memset(g,0,sizeof *g);}
void hgb_destroy(Hgb *g){free(g->cart.rom);free(g->cart.ram);g->cart.rom=NULL;g->cart.ram=NULL;}
static void palette_gray(uint8_t *p){static const uint16_t c[]={0x7fff,0x56b5,0x294a,0};for(int i=0;i<32;i++){p[i*2]=c[i%4];p[i*2+1]=c[i%4]>>8;}}
void hgb_reset(Hgb *g,bool use_boot){
 HgbCart cart=g->cart;HgbModel model=g->model;uint8_t boot[2304];size_t size=g->boot_size;memcpy(boot,g->boot,size);
 void (*fn)(uint8_t,void*)=g->serial_out;void *user=g->serial_user;
 memset(g,0,sizeof *g);g->cart=cart;g->model=model;g->boot_size=size;memcpy(g->boot,boot,size);g->serial_out=fn;g->serial_user=user;
 g->cart.bank=1;g->cart.high=g->cart.mode=g->cart.ram_bank=g->cart.latch_prev=0;g->cart.ram_enable=false;g->cart.latched=false;
 g->boot_active=use_boot&&size;
 g->cgb_mode=model==HGB_CGB&&(g->boot_active||(cart.rom&&(cart.rom[0x143]&0x80)));
 memset(g->io,0xff,sizeof g->io);
 memset(g->io+0x10,0,0x30);
 R(g,0xff00)=0x30;R(g,0xff01)=0;R(g,0xff02)=0;R(g,0xff05)=R(g,0xff06)=R(g,0xff07)=0;
 R(g,0xff0f)=0;R(g,0xff40)=0;R(g,0xff41)=0;R(g,0xff42)=R(g,0xff43)=R(g,0xff45)=0;
 R(g,0xff46)=0xff;R(g,0xff47)=0xfc;R(g,0xff48)=R(g,0xff49)=0xff;R(g,0xff4a)=R(g,0xff4b)=0;R(g,0xff4c)=0;R(g,0xff4d)=R(g,0xff4f)=R(g,0xff68)=R(g,0xff6a)=R(g,0xff6c)=0;R(g,0xff70)=1;
 palette_gray(g->bgpal);palette_gray(g->objpal);
 for(unsigned i=0;i<160*144;i++)g->ppu.pixels[i]=0x7fff;
 if(g->boot_active){memset(g->bgpal,0xff,64);memset(g->objpal,0xff,64);return;}
 g->cpu.sp=0xfffe;g->cpu.pc=0x100;
 if(model==HGB_CGB){g->cpu.a=0x11;g->cpu.f=0x80;g->cpu.d=0xff;g->cpu.e=0x56;g->cpu.l=0x0d;g->div=0x267c;}
 else{g->cpu.a=1;g->cpu.f=0xb0;g->cpu.c=0x13;g->cpu.e=0xd8;g->cpu.h=1;g->cpu.l=0x4d;g->div=0xabcc;}
 R(g,0xff0f)=1;R(g,0xff40)=0x91;g->ppu.mode=2;
 R(g,0xff26)=0x80;R(g,0xff11)=0x80;R(g,0xff12)=0xf3;R(g,0xff24)=0x77;R(g,0xff25)=0xf3;
}
bool hgb_load_bytes(Hgb *g,const uint8_t *rom,size_t n,HgbModel model,const uint8_t *boot,size_t size){
 if(n<0x150){snprintf(g->error,sizeof g->error,"ROM too small");return false;}
 HgbModel picked=model==HGB_AUTO?((rom[0x143]&0x80)?HGB_CGB:HGB_DMG):model;
 if(picked==HGB_DMG&&(rom[0x143]&0xc0)==0xc0){snprintf(g->error,sizeof g->error,"CGB-only game requires CGB");return false;}
 if(size&&(!boot||size!=(picked==HGB_CGB?2304u:256u))){snprintf(g->error,sizeof g->error,"Invalid boot ROM size");return false;}
 if(!hgb_cart_load(g,rom,n))return false;
 g->model=picked;g->boot_size=size;if(size)memcpy(g->boot,boot,size);hgb_reset(g,size!=0);return true;
}
static uint8_t *read_file(const char *path,size_t *n,size_t max){
 if(!path||!*path)return NULL;
 FILE *f=fopen(path,"rb");if(!f)return NULL;
 if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long size=ftell(f);rewind(f);
 if(size<=0||(unsigned long)size>max){fclose(f);return NULL;}
 uint8_t *p=malloc((size_t)size);if(!p||fread(p,1,(size_t)size,f)!=(size_t)size){free(p);fclose(f);return NULL;}fclose(f);*n=(size_t)size;return p;
}
bool hgb_load(Hgb *g,const char *path,HgbModel model,HgbBoot policy,const char *dmg,const char *cgb){
 size_t n=0,bn=0;uint8_t *rom=read_file(path,&n,8*1024*1024),*boot=NULL;
 if(!rom||n<0x150){free(rom);snprintf(g->error,sizeof g->error,"Cannot read ROM: %.150s",path);return false;}
 bool color=model==HGB_CGB||(model==HGB_AUTO&&(rom[0x143]&0x80));
 if(policy!=HGB_BOOT_SKIP){
  boot=read_file(color?cgb:dmg,&bn,2304);
  if(boot&&bn!=(color?2304u:256u)){free(boot);boot=NULL;bn=0;snprintf(g->error,sizeof g->error,"Boot ROM has wrong size");free(rom);return false;}
  if(!boot&&policy==HGB_BOOT_REQUIRE){snprintf(g->error,sizeof g->error,"Required boot ROM missing");free(rom);return false;}
 }
 bool ok=hgb_load_bytes(g,rom,n,model,boot,bn);free(boot);free(rom);return ok;
}
// Some games poll flags set by their VBlank handler instead of using HALT.
// Observe a complete iteration before treating it as idle. The CPU and all
// writable state touched by the loop must return to their entry values.
typedef struct {
    HgbCpu cpu;
    uint16_t bank;
    uint64_t dots;
    uint8_t hram[127];
} LoopSample;

static void check_loop(Hgb *g,LoopSample *sample,uint64_t target){
    if(g->model!=HGB_DMG || g->cgb_mode || g->boot_active || g->double_speed ||
       g->dma_active || g->hdma_active || g->stall || g->cart.rtc ||
       g->timer_delay || (R(g,0xff07)&4) || (R(g,0xff02)&0x81)==0x81 ||
       (g->ie&2) || (g->ie&R(g,0xff0f)&31) || !(R(g,0xff40)&128) ||
       g->ppu.ly>=144 || g->cpu.halt || g->cpu.halt_bug || g->cpu.stop ||
       g->cpu.locked || g->cpu.ei_delay){
        g->observing_loop=false;
        return;
    }
    uint64_t now=g->dots+4u*g->pending_mcycles;
    if(now>=target) return;
    if(g->observing_loop && sample->bank==g->cart.bank &&
       !memcmp(&sample->cpu,&g->cpu,sizeof g->cpu) &&
       !memcmp(sample->hram,g->hram,sizeof g->hram)){
        g->observing_loop=false;
        hgb_flush_cpu(g);
        unsigned period=(unsigned)(now-sample->dots);
        unsigned room=(144u-g->ppu.ly)*456u-g->ppu.dot-1u;
        if(room>target-now) room=(unsigned)(target-now);
        if(!period || period>room) return;
        // Never cross VBlank, an input update or a partial iteration.
        uint64_t end=now+room-room%period;
        while(g->dots<end){
            if(!hgb_idle_span(g,(unsigned)(end-g->dots))) hgb_tick(g,4);
        }
        return;
    }
    sample->cpu=g->cpu;
    sample->bank=g->cart.bank;
    sample->dots=now;
    memcpy(sample->hram,g->hram,sizeof sample->hram);
    g->observing_loop=true;
}

void hgb_run_frame(Hgb *g){
    LoopSample sample={0};
    g->observing_loop=false;
    uint64_t target = g->dots + HGB_FRAME_DOTS;
    while(g->dots + 4u*g->pending_mcycles < target){
        if(g->cpu.halt) hgb_flush_cpu(g);
        if(g->cpu.halt && !g->stall && !(g->ie & R(g,0xff0f) & 31)
           && hgb_idle_span(g,(unsigned)(target-g->dots))) continue;
        uint16_t pc = g->cpu.pc;
        hgb_cpu_step(g);
        unsigned back = (unsigned)pc - g->cpu.pc;
        if(back>=6 && back<=48 && pc<0x8000)
            check_loop(g,&sample,target);
        // A taken two-byte JR back by five or six bytes can end a LY wait.
        if(back==3 || back==4){
            hgb_flush_cpu(g);
            if(g->dots<target)
                hgb_repeat_ly(g,(unsigned)(target-g->dots),back+2);
        }
    }
    hgb_flush_cpu(g);
    g->observing_loop=false;
    hgb_sync_audio(g);
}
