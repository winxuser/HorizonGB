#include "hgb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Hgb gb;
static void output(uint8_t v,void *p){(void)p;putchar(v);fflush(stdout);}
static int ppm(const char *path){FILE *f=fopen(path,"wb");if(!f)return 0;fprintf(f,"P6\n160 144\n255\n");for(int i=0;i<160*144;i++){unsigned v=gb.ppu.pixels[i];uint8_t rgb[3]={(v&31)*255/31,((v>>5)&31)*255/31,((v>>10)&31)*255/31};fwrite(rgb,1,3,f);}return fclose(f)==0;}
static void put16(FILE *f,unsigned v){fputc(v&255,f);fputc((v>>8)&255,f);}
static void put32(FILE *f,unsigned v){put16(f,v);put16(f,v>>16);}
static void wav_header(FILE *f,unsigned n){rewind(f);fwrite("RIFF",1,4,f);put32(f,36+n*4);fwrite("WAVEfmt ",1,8,f);put32(f,16);put16(f,1);put16(f,2);put32(f,HGB_AUDIO_RATE);put32(f,HGB_AUDIO_RATE*4);put16(f,4);put16(f,16);fwrite("data",1,4,f);put32(f,n*4);}
int main(int argc,char **argv){
 if(argc<2){fprintf(stderr,"Usage: %s ROM [--frames N] [--model auto|dmg|cgb] [--boot FILE] [--ppm FILE] [--wav FILE] [--save FILE] [--press FRAME:KEY]\n",argv[0]);return 2;}
 int frames=300; struct {int frame,mask;} presses[128]; int npress=0;const char *boot=NULL,*shot=NULL,*wav=NULL,*save=NULL;HgbModel model=HGB_AUTO;
 for(int i=2;i<argc;i++){
  if(i+1==argc){fprintf(stderr,"Missing option argument\n");return 2;}
  const char *a=argv[i],*v=argv[++i];
  if(!strcmp(a,"--frames"))frames=atoi(v);
  else if(!strcmp(a,"--boot"))boot=v;
  else if(!strcmp(a,"--ppm"))shot=v;
  else if(!strcmp(a,"--wav"))wav=v;
  else if(!strcmp(a,"--save"))save=v;
  else if(!strcmp(a,"--press")){if(npress>=128||sscanf(v,"%d:%d",&presses[npress].frame,&presses[npress].mask)!=2)return 2;npress++;}
  else if(!strcmp(a,"--model")){if(!strcmp(v,"dmg"))model=HGB_DMG;else if(!strcmp(v,"cgb"))model=HGB_CGB;else if(strcmp(v,"auto"))return 2;}
  else{fprintf(stderr,"Unknown option %s\n",a);return 2;}
 }
 if(frames<0||frames>1000000)return 2;
 hgb_init(&gb);gb.serial_out=output;
 if(!hgb_load(&gb,argv[1],model,boot?HGB_BOOT_REQUIRE:HGB_BOOT_SKIP,boot,boot)){fprintf(stderr,"%s\n",gb.error);return 1;}
 if(save&&!hgb_load_save(&gb,save)){fprintf(stderr,"Cannot read save\n");hgb_destroy(&gb);return 1;}
 FILE *audio=wav?fopen(wav,"wb"):NULL;if(wav&&!audio)return 1;if(audio)wav_header(audio,0);unsigned samples=0;
 for(int i=0;i<frames;i++){
  uint8_t buttons=0;for(int j=0;j<npress;j++)if(i>=presses[j].frame&&i<presses[j].frame+4)buttons|=presses[j].mask;hgb_set_keys(&gb,buttons);hgb_run_frame(&gb);
  if(gb.cpu.locked){fprintf(stderr,"\n%s\n",gb.error);break;}
  int16_t pcm[2048];unsigned n=hgb_audio_read(&gb,pcm,1024);if(audio){for(unsigned j=0;j<n*2;j++)put16(audio,(uint16_t)pcm[j]);samples+=n;}
 }
 if(audio){wav_header(audio,samples);fclose(audio);}
 printf("\n%s | %s | CRC %08X | PPU frames %llu | PC %04X | %llu dots | framebuffer %08X\n",gb.cart.title,gb.cgb_mode?"CGB":"DMG",gb.cart.crc,(unsigned long long)gb.ppu.frames,gb.cpu.pc,(unsigned long long)gb.dots,hgb_crc32(gb.ppu.pixels,sizeof gb.ppu.pixels));
 bool ok=!gb.cpu.locked;
 if(shot&&!ppm(shot))ok=false;
 if(save&&!hgb_save(&gb,save))ok=false;
 hgb_destroy(&gb);return ok?0:1;
}
