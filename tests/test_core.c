#include "hgb.h"
#include "hgb_frontend.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static Hgb g;
static unsigned assertions;
#define CHECK(x) do{assertions++;if(!(x)){fprintf(stderr,"FAIL %s:%d %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static uint8_t *rom(unsigned banks,unsigned type,unsigned ram,unsigned color){
 uint8_t *p=calloc(banks,16384);CHECK(p!=NULL);for(unsigned i=0;i<banks;i++){p[i*16384]=i;p[i*16384+1]=i>>8;}
 memcpy(p+0x134,"HGB TEST",8);p[0x147]=type;p[0x149]=ram;p[0x143]=color;return p;
}
static void load(unsigned color){uint8_t *p=rom(2,0,0,color);CHECK(hgb_load_bytes(&g,p,32768,HGB_AUTO,NULL,0));free(p);hgb_write(&g,0xff40,0);}
static void program(const uint8_t *p,size_t n){memcpy(g.cart.rom+0x100,p,n);g.cpu.pc=0x100;g.cpu.locked=g.cpu.halt=g.cpu.stop=g.cpu.halt_bug=false;}
static void test_cpu(void){
 load(0);
 const uint8_t code[]={0x3e,0x0f,0xc6,1,0xce,0xef,0x37,0xce,0,0xd6,1,0x06,0x80,0xcb,0x00,0xcb,0x78,0x31,0xf8,0xdf,0xe8,8,0xf5,0xc1};
 program(code,sizeof code);
 CHECK(hgb_step(&g)==8&&g.cpu.a==15);CHECK(hgb_step(&g)==8&&g.cpu.a==16&&g.cpu.f==0x20);
 CHECK(hgb_step(&g)==8&&g.cpu.a==255&&g.cpu.f==0);CHECK(hgb_step(&g)==4&&g.cpu.f==0x10);
 CHECK(hgb_step(&g)==8&&g.cpu.a==0&&g.cpu.f==0xb0);
 CHECK(hgb_step(&g)==8&&g.cpu.a==255&&g.cpu.f==0x70);CHECK(hgb_step(&g)==8&&g.cpu.b==128);
 CHECK(hgb_step(&g)==8&&g.cpu.b==1&&g.cpu.f==0x10);
 CHECK(hgb_step(&g)==8&&g.cpu.f==0xb0);
 CHECK(hgb_step(&g)==12&&g.cpu.sp==0xdff8);CHECK(hgb_step(&g)==16&&g.cpu.sp==0xe000&&g.cpu.f==0x30);
 CHECK(hgb_step(&g)==16);CHECK(hgb_step(&g)==12&&g.cpu.b==255&&g.cpu.c==0x30);
 const uint8_t sub[]={0xcd,0x06,0x01,0x18,0x04,0,0x3c,0xc9,0,0};
 program(sub,sizeof sub);g.cpu.sp=0xdfff;g.cpu.a=0;
 CHECK(hgb_step(&g)==24&&g.cpu.pc==0x106);CHECK(hgb_step(&g)==4&&g.cpu.a==1);CHECK(hgb_step(&g)==16&&g.cpu.pc==0x103);CHECK(hgb_step(&g)==12&&g.cpu.pc==0x109);
 const uint8_t ei[]={0xfb,0x00,0x00};program(ei,sizeof ei);g.ie=1;hgb_write(&g,0xff0f,1);
 CHECK(hgb_step(&g)==4&&!g.cpu.ime);CHECK(hgb_step(&g)==4&&g.cpu.ime);CHECK(hgb_step(&g)==20&&g.cpu.pc==0x40&&!g.cpu.ime);
 const uint8_t halt[]={0x76,0x04,0};program(halt,sizeof halt);g.cpu.b=0;g.cpu.ime=false;hgb_write(&g,0xff0f,1);
 CHECK(hgb_step(&g)==4&&g.cpu.halt_bug);CHECK(hgb_step(&g)==4&&g.cpu.b==1&&g.cpu.pc==0x101);CHECK(hgb_step(&g)==4&&g.cpu.b==2&&g.cpu.pc==0x102);
 // Every base opcode and every CB opcode is decoded; this is coverage, not exhaustive correctness.
 static const uint8_t illegal[]={0xd3,0xdb,0xdd,0xe3,0xe4,0xeb,0xec,0xed,0xf4,0xfc,0xfd};
 for(unsigned i=0;i<256;i++){
  hgb_reset(&g,false);hgb_write(&g,0xff40,0);hgb_write(&g,0xff0f,0);g.cpu.h=0xc0;g.cpu.l=0;g.cpu.sp=0xdff0;
  uint8_t b[]={i,0,0};program(b,3);unsigned n=hgb_step(&g);
  bool bad=false;for(unsigned j=0;j<sizeof illegal;j++)if(i==illegal[j])bad=true;
  CHECK(g.cpu.locked==bad&&n>=4&&n<=24&&n%4==0&&(g.cpu.f&15)==0);
 }
 for(unsigned i=0;i<256;i++){
  hgb_reset(&g,false);hgb_write(&g,0xff40,0);g.cpu.h=0xc0;g.cpu.l=0;
  uint8_t b[]={0xcb,i};program(b,2);unsigned n=hgb_step(&g);
  unsigned expect=(i&7)==6?(i>>6==1?12:16):8;
  CHECK(!g.cpu.locked&&n==expect&&(g.cpu.f&15)==0);
 }
}
static void test_boot(void){
 uint8_t *p=rom(2,0,0,0);uint8_t b[2304]={0};b[0xfc]=0x3e;b[0xfd]=1;b[0xfe]=0xe0;b[0xff]=0x50;p[0x100]=0x06;p[0x101]=0x57;
 CHECK(hgb_load_bytes(&g,p,32768,HGB_DMG,b,256));
 CHECK(g.cpu.pc==0&&g.boot_active&&hgb_read(&g,0xfc)==0x3e&&hgb_read(&g,0x100)==6);
 g.cpu.pc=0xfc;hgb_step(&g);hgb_step(&g);CHECK(!g.boot_active&&g.cpu.pc==0x100);hgb_step(&g);CHECK(g.cpu.b==0x57);hgb_write(&g,0xff50,0);CHECK(!g.boot_active);
 hgb_reset(&g,true);CHECK(g.boot_active&&g.cpu.pc==0);
 p[0x143]=0xc0;b[0x200]=0xab;b[0x8ff]=0xdd;p[0x200]=0x12;p[0x900]=0x56;
 CHECK(hgb_load_bytes(&g,p,32768,HGB_AUTO,b,2304));CHECK(g.cgb_mode&&hgb_read(&g,0x100)==6&&hgb_read(&g,0x200)==0xab&&hgb_read(&g,0x8ff)==0xdd&&hgb_read(&g,0x900)==0x56);
 hgb_write(&g,0xff50,1);CHECK(g.cgb_mode&&hgb_read(&g,0x200)==0x12);
 CHECK(!hgb_load_bytes(&g,p,32768,HGB_DMG,NULL,0));free(p);
}
static void test_mappers(void){
 uint8_t *p=rom(128,3,3,0);CHECK(hgb_load_bytes(&g,p,128*16384,HGB_DMG,NULL,0));free(p);
 CHECK(hgb_read(&g,0x4000)==1);hgb_write(&g,0x2000,0);CHECK(hgb_read(&g,0x4000)==1);
 hgb_write(&g,0x4000,2);CHECK(hgb_read(&g,0x4000)==65);hgb_write(&g,0x6000,1);CHECK(hgb_read(&g,0)==64);
 CHECK(hgb_read(&g,0xa000)==255);hgb_write(&g,0,10);hgb_write(&g,0xa111,0x45);hgb_write(&g,0x4000,1);CHECK(hgb_read(&g,0xa111)==0);hgb_write(&g,0x4000,2);CHECK(hgb_read(&g,0xa111)==0x45);
 p=rom(16,6,0,0);CHECK(hgb_load_bytes(&g,p,16*16384,HGB_AUTO,NULL,0));free(p);
 hgb_write(&g,0x2100,7);CHECK(hgb_read(&g,0x4000)==7);hgb_write(&g,0,10);hgb_write(&g,0xa000,0xab);CHECK(hgb_read(&g,0xa200)==0xfb);
 p=rom(128,0x10,3,0x80);CHECK(hgb_load_bytes(&g,p,128*16384,HGB_AUTO,NULL,0));free(p);
 hgb_write(&g,0x2000,80);CHECK(hgb_read(&g,0x4000)==80);hgb_write(&g,0,10);hgb_write(&g,0x4000,8);hgb_write(&g,0xa000,47);hgb_write(&g,0x6000,0);hgb_write(&g,0x6000,1);CHECK(hgb_read(&g,0xa000)==47);hgb_write(&g,0xa000,12);CHECK(hgb_read(&g,0xa000)==47);hgb_write(&g,0x6000,0);hgb_write(&g,0x6000,1);CHECK(hgb_read(&g,0xa000)==12);
 p=rom(512,0x1b,4,0xc0);CHECK(hgb_load_bytes(&g,p,512*16384,HGB_AUTO,NULL,0));free(p);
 hgb_write(&g,0x2000,0x88);hgb_write(&g,0x3000,1);CHECK(hgb_read(&g,0x4000)==0x88&&hgb_read(&g,0x4001)==1);
 hgb_write(&g,0,10);hgb_write(&g,0x4000,15);hgb_write(&g,0xa000,0x77);hgb_write(&g,0x4000,0);CHECK(hgb_read(&g,0xa000)==0);hgb_write(&g,0x4000,15);CHECK(hgb_read(&g,0xa000)==0x77);
 CHECK(hgb_save(&g,"build/test.sav"));hgb_write(&g,0xa000,0);CHECK(hgb_load_save(&g,"build/test.sav")&&hgb_read(&g,0xa000)==0x77);
 FILE *extra=fopen("build/test.sav","ab");CHECK(extra!=NULL);fputc(42,extra);fclose(extra);CHECK(!hgb_load_save(&g,"build/test.sav")&&hgb_read(&g,0xa000)==0x77);CHECK(hgb_save(&g,"build/test.sav"));
 CHECK(hgb_save_state(&g,"build/test.hgs"));g.cpu.a=0x42;hgb_write(&g,0xa000,0);CHECK(hgb_load_state(&g,"build/test.hgs")&&g.cpu.a!=0x42&&hgb_read(&g,0xa000)==0x77);
 FILE *f=fopen("build/test.hgs","r+b");CHECK(f!=NULL);fseek(f,50,SEEK_SET);int b=fgetc(f);fseek(f,50,SEEK_SET);fputc(b^1,f);fclose(f);CHECK(!hgb_load_state(&g,"build/test.hgs"));
}
static void test_bus(void){
 load(0x80);
 hgb_write(&g,0xff70,3);hgb_write(&g,0xd234,0x77);hgb_write(&g,0xff70,1);CHECK(hgb_read(&g,0xd234)==0);hgb_write(&g,0xff70,3);CHECK(hgb_read(&g,0xf234)==0x77);
 hgb_write(&g,0xff4f,1);hgb_write(&g,0x8000,0x91);hgb_write(&g,0xff4f,0);CHECK(hgb_read(&g,0x8000)==0);hgb_write(&g,0xff4f,1);CHECK(hgb_read(&g,0x8000)==0x91);
 hgb_write(&g,0xff68,0x83);hgb_write(&g,0xff69,0x17);CHECK(g.bgpal[3]==0x17&&(hgb_read(&g,0xff68)&63)==4);
 hgb_write(&g,0xff04,0);hgb_write(&g,0xff05,255);hgb_write(&g,0xff06,0x8a);hgb_write(&g,0xff07,5);g.cpu.halt=true;
 for(int i=0;i<4;i++)hgb_step(&g);
 CHECK(hgb_read(&g,0xff05)==0);hgb_step(&g);CHECK(hgb_read(&g,0xff05)==0x8a&&(hgb_read(&g,0xff0f)&4));
 hgb_write(&g,0xff00,0x10);hgb_set_keys(&g,HGB_A);CHECK((hgb_read(&g,0xff00)&15)==14&&(hgb_read(&g,0xff0f)&16));
 hgb_set_keys(&g,0);CHECK((hgb_read(&g,0xff00)&15)==15);
 for(unsigned i=0;i<160;i++)hgb_write(&g,0xc000+i,i);
 hgb_write(&g,0xff46,0xc0);CHECK(g.dma_active);
 for(int i=0;i<160;i++)hgb_step(&g);
 CHECK(!g.dma_active&&g.oam[0]==0&&g.oam[159]==159);
 hgb_write(&g,0xff51,0xc0);hgb_write(&g,0xff52,0);hgb_write(&g,0xff53,0);hgb_write(&g,0xff54,0x10);hgb_write(&g,0xff55,0);
 CHECK(g.vram[1][0x10]==0&&g.vram[1][0x1f]==15&&hgb_read(&g,0xff55)==255);
 hgb_step(&g);g.cpu.halt=false;const uint8_t stop[]={0x10,0,0};program(stop,sizeof stop);hgb_write(&g,0xff4d,1);hgb_step(&g);CHECK(g.double_speed);
 uint64_t dots=g.dots;hgb_step(&g);CHECK(g.dots-dots==2);
}
static void test_ppu(void){
 load(0);hgb_write(&g,0xff47,0xe4);hgb_write(&g,0x8000,0x80);hgb_write(&g,0x8001,0x40);hgb_write(&g,0xff40,0x91);g.cpu.halt=true;
 for(int i=0;i<63;i++)hgb_step(&g);
 CHECK(g.ppu.mode==0&&g.ppu.pixels[0]==0x56b5&&g.ppu.pixels[1]==0x294a&&g.ppu.pixels[2]==0x7fff);
 hgb_run_frame(&g);CHECK(g.ppu.frames==1);
 load(0x80);hgb_write(&g,0xff4f,1);hgb_write(&g,0x8000,0x80);hgb_write(&g,0x9800,0x0a);hgb_write(&g,0xff4f,0);
 g.bgpal[18]=0x1f;g.bgpal[19]=0;hgb_write(&g,0xff40,0x91);g.cpu.halt=true;for(int i=0;i<63;i++)hgb_step(&g);
 CHECK(g.ppu.pixels[0]==0x001f);CHECK(hgb_display_color(0x001f,true,0,0)==0xff0000);
}
static void test_audio(void){
 load(0);hgb_write(&g,0xff26,0x80);hgb_write(&g,0xff24,0x77);hgb_write(&g,0xff25,0x11);hgb_write(&g,0xff11,0x80);hgb_write(&g,0xff12,0xf0);hgb_write(&g,0xff13,0);hgb_write(&g,0xff14,0x87);
 g.cpu.halt=true;hgb_run_frame(&g);int16_t b[2048];unsigned n=hgb_audio_read(&g,b,1024);CHECK(n>=548&&n<=550);int lo=0,hi=0;for(unsigned i=0;i<n*2;i++){if(b[i]<lo)lo=b[i];if(b[i]>hi)hi=b[i];}CHECK(lo<0&&hi>0);
}
static void test_frontend(void){
 static HgbConfig c,d;static HgbLibrary lib;
 hgb_config_default(&c,"build/test-library");CHECK(hgb_make_dirs(&c));
 CHECK(hgb_add_dir(&c,"build")&&c.ndirs==2);c.scale=3;CHECK(hgb_config_save(&c));hgb_config_default(&d,"build/test-library");CHECK(hgb_config_load(&d)&&d.ndirs==2&&d.scale==3);
 uint8_t *p=rom(2,0,0,0x80);FILE *f=fopen("build/test-library/roms/demo.gb","wb");CHECK(f&&fwrite(p,1,32768,f)==32768);fclose(f);free(p);
 // Avoid parent directory overlap in this test; file metadata follows header, not extension.
 c.ndirs=1;hgb_library_scan(&lib,&c);CHECK(lib.count==1&&lib.game[0].color&&!strcmp(lib.game[0].name,"demo"));
 FILE *cover=fopen("build/test-library/covers/demo.gb.ppm","wb");CHECK(cover!=NULL);fputs("P6\n1 1\n255\n",cover);fwrite("\x12\x34\x56",1,3,cover);fclose(cover);
 uint8_t *rgb=NULL;unsigned w,h;CHECK(hgb_cover_load(&c,&lib.game[0],&rgb,&w,&h)&&w==1&&h==1&&rgb[0]==0x12&&rgb[2]==0x56);free(rgb);
 lib.game[0].favorite=true;hgb_library_save_meta(&lib,&c);hgb_library_scan(&lib,&c);CHECK(lib.game[0].favorite);
 char path[HGB_PATH];CHECK(hgb_save_path(path,sizeof path,&c,&lib.game[0],&g)&&strstr(path,".sav"));
 c.alongside=1;CHECK(hgb_save_path(path,sizeof path,&c,&lib.game[0],&g)&&strstr(path,"demo.sav"));
}
static void test_fetch_paths(void){
 uint8_t *p=rom(64,1,0,0);
 // LD BC,d16 crosses into selected ROM bank 2.
 p[0x3ffe]=1;p[0x3fff]=0x34;p[2*16384]=0x12;
 // MBC1 mode 1 remaps the low ROM window to bank 32.
 p[32*16384+0x100]=1;p[32*16384+0x101]=0x78;p[32*16384+0x102]=0x56;
 CHECK(hgb_load_bytes(&g,p,64*16384,HGB_AUTO,NULL,0));free(p);
 hgb_write(&g,0x2000,2);g.cpu.pc=0x3ffe;
 CHECK(hgb_step(&g)==12 && g.cpu.b==0x12 && g.cpu.c==0x34);
 hgb_write(&g,0x4000,1);hgb_write(&g,0x6000,1);g.cpu.pc=0x100;
 CHECK(hgb_step(&g)==12 && g.cpu.b==0x56 && g.cpu.c==0x78);
 load(0);
 const uint8_t rw[]={0xea,0x34,0xd2,0xfa,0x34,0xd2};
 program(rw,sizeof rw);g.cpu.a=0xa5;
 CHECK(hgb_step(&g)==16 && g.wram[1][0x234]==0xa5);
 g.cpu.a=0;
 CHECK(hgb_step(&g)==16 && g.cpu.a==0xa5);
 g.cpu.pc=0x100;hgb_write(&g,0xff46,0xc0);
 CHECK(hgb_step(&g)==16 && g.cpu.pc==0x38);
}
int main(void){hgb_init(&g);test_fetch_paths();test_cpu();test_boot();test_mappers();test_bus();test_ppu();test_audio();test_frontend();hgb_destroy(&g);printf("PASS: %u checks (CPU opcode coverage, boot ROM, banking, saves, DMA, timer, PPU, audio, library)\n",assertions);return 0;}
