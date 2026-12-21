// HorizonGB native dual-screen frontend. The platform-independent core lives in source/core.
#include <3ds.h>
#include "hgb.h"
#include "hgb_frontend.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <inttypes.h>
#include <errno.h>

#define BG 0x101923
#define CARD 0x1a2a3b
#define INSET 0x22384c
#define BLUE 0x76c8ff
#define WHITE 0xf0f5fa
#define MUTED 0x9bb0c2
#define GOLD 0xf8cc76
#define RED 0xff8585
#define ROOT "sdmc:/3ds/HorizonGB"
#define HGB_BUILD_LABEL "S8"
#define ROWS 8
typedef struct {uint8_t *p;int w,h;} Surface;
static Surface top,bot;
// Cached bottom-screen interface
static uint8_t bottom_cache[320 * 240 * 3];
static bool bottom_cache_valid = false;

static int cached_screen = -1;
static unsigned cached_slot;
static unsigned cached_quick_sel;
static bool cached_fast;
static bool cached_paused;
static bool cached_cgb;
static Hgb gb;
static HgbConfig cfg;
static HgbLibrary lib;
static HgbGame active;
static HgbEntry entries[HGB_MAX_FOLDERS];
static unsigned visible[HGB_MAX_GAMES],nvisible,filter,sel,scroll,bs,bo,entry_count,slot,settings_sel,quick_sel;
static uint32_t color_lut[32768];
static unsigned lut_tag=~0u;
static char cover_path[HGB_PATH];
static uint8_t *cover_rgb;
static unsigned cover_w,cover_h;
static char browse_path[HGB_PATH]="sdmc:/",save_path[HGB_PATH],notice[150];
static bool running,paused,dbg,fast,quit;
static int notice_frames,screen,choose; // 0 library, 1 settings, 2 directory manager, 3 browser, 4 gameplay, 5 quick menu
enum { CH_DIR,CH_ROM,CH_DMG,CH_CGB,CH_SAVE,CH_STATE,CH_SHOT };
static const char *filters[]={"ALL GAMES","GAME BOY","GAME BOY COLOR","FAVOURITES","RECENT"};
static const char *scales[]={"NATIVE 1X","ASPECT FIT","WIDE","FULL SCREEN"};
static const char *palettes[]={"GRAYSCALE","DMG GREEN","POCKET"};
static const char *boots[]={"PREFER BIOS","REQUIRE BIOS","FAST BOOT"};
static const char *models[]={"AUTO","DMG","CGB"};
static const char *setting_names[]={"ROM DIRECTORIES","OPEN ROM FILE","DMG BIOS FILE","CGB BIOS FILE","BOOT POLICY","HARDWARE","SCREEN SCALE","DMG PALETTE","CGB LCD CORRECTION","RECURSIVE SCAN","SAVES BESIDE ROM","SAVE DIRECTORY","STATE DIRECTORY","SCREENSHOT DIRECTORY","FAST FORWARD","VOLUME","RESCAN LIBRARY","BACK"};
#define SET_COUNT (sizeof setting_names/sizeof setting_names[0])
// Compact original bitmap lettering; uppercase to remain legible on a 320px touchscreen.
static const uint8_t font[36][7]={
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,1,14}
};
static void rect(Surface s,int x,int y,int w,int h,uint32_t c){
 if(x<0){w+=x;x=0;}if(y<0){h+=y;y=0;}if(x+w>s.w)w=s.w-x;if(y+h>s.h)h=s.h-y;if(w<=0||h<=0)return;
 for(int i=x;i<x+w;i++){uint8_t *p=s.p+3*(i*s.h+s.h-y-h);for(int j=0;j<h;j++){*p++=c;*p++=c>>8;*p++=c>>16;}}
}
static void glyph(Surface s,int x,int y,char c,int size,uint32_t col){
 c=toupper((unsigned char)c);
 const uint8_t *f=c>='A'&&c<='Z'?font[c-'A']:c>='0'&&c<='9'?font[26+c-'0']:NULL;
 uint8_t other[7]={0};
 if(!f){switch(c){case '.':other[6]=4;break;case ':':other[2]=4;other[5]=4;break;case '/':for(int i=0;i<7;i++)other[i]=1u<<((i*4)/6);break;case '-':other[3]=14;break;case '_':other[6]=31;break;case '+':other[2]=other[4]=4;other[3]=14;break;case '>':other[1]=8;other[2]=4;other[3]=2;other[4]=4;other[5]=8;break;case '[':other[0]=other[6]=14;for(int i=1;i<6;i++)other[i]=8;break;case ']':other[0]=other[6]=14;for(int i=1;i<6;i++)other[i]=2;break;case '*':other[1]=4;other[2]=21;other[3]=14;other[4]=21;other[5]=4;break;case '%':other[0]=17;other[1]=2;other[2]=4;other[3]=8;other[4]=17;break;case ' ':break;default:other[0]=14;other[1]=17;other[2]=2;other[3]=4;other[5]=4;break;}f=other;}
 for(int row=0;row<7;row++)for(int k=0;k<5;k++)if(f[row]&(1<<(4-k)))rect(s,x+k*size,y+row*size,size,size,col);
}
static void txt(Surface s,int x,int y,int size,uint32_t c,const char *str){while(*str&&x+5*size<=s.w-3){glyph(s,x,y,*str++,size,c);x+=6*size;}}
static void button(Surface s,int x,int y,int w,int h,const char *name,bool focus){rect(s,x,y,w,h,focus?0x285477:INSET);if(focus)rect(s,x,y,3,h,BLUE);txt(s,x+7,y+(h-7)/2,1,focus?WHITE:MUTED,name);}
static void header(Surface s,const char *title){rect(s,0,0,s.w,s.h,BG);rect(s,0,0,s.w,28,CARD);rect(s,0,27,s.w,1,0x31506c);txt(s,9,7,2,BLUE,title);}
static void msg(const char *m)
{
    snprintf(notice, sizeof notice, "%.*s",
             (int)(sizeof notice - 1), m);
    notice_frames = 180;
}
static void persist(void){if(!hgb_config_save(&cfg))msg("CONFIG SAVE FAILED");}
static void filter_games(void){
 nvisible=0;
 for(unsigned i=0;i<lib.count;i++){HgbGame *g=&lib.game[i];if(filter==1&&g->color)continue;if(filter==2&&!g->color)continue;if(filter==3&&!g->favorite)continue;if(filter==4&&!g->recent)continue;visible[nvisible++]=i;}
 if(filter==4)for(unsigned i=1;i<nvisible;i++){unsigned v=visible[i],j=i;while(j&&lib.game[visible[j-1]].recent<lib.game[v].recent){visible[j]=visible[j-1];j--;}visible[j]=v;}
 sel=scroll=0;
}
static void rescan(void){cover_path[0]=0;free(cover_rgb);cover_rgb=NULL;hgb_library_scan(&lib,&cfg);filter_games();}
static void move(unsigned *i,unsigned *off,unsigned n,int delta){if(!n){*i=*off=0;return;}int v=(int)*i+delta;if(v<0)v=0;if(v>=(int)n)v=n-1;*i=v;if(*i<*off)*off=*i;if(*i>=*off+ROWS)*off=*i-ROWS+1;}
static void browse_update(void){entry_count=hgb_browse(browse_path,entries,HGB_MAX_FOLDERS,choose==CH_ROM||choose==CH_DMG||choose==CH_CGB);bs=bo=0;}
static void browse_start(int mode){choose=mode;snprintf(browse_path,sizeof browse_path,"sdmc:/");browse_update();screen=3;}
static void browse_parent(void){if(!strcmp(browse_path,"sdmc:/"))return;char *p=strrchr(browse_path,'/');if(p){if(p==browse_path+5)p[1]=0;else *p=0;}browse_update();}
static bool save_game(void){if(running&&gb.cart.battery&&!hgb_save(&gb,save_path)){char why[80];snprintf(why,sizeof why,"SAVE FAILED ERR %d CHECK SD",errno);msg(why);return false;}return true;}
static bool launch(const HgbGame *g){
 if(running&&!save_game())return false;
 if(!hgb_load(&gb,g->path,(HgbModel)cfg.model,(HgbBoot)cfg.boot,cfg.dmg,cfg.cgb)){msg(gb.error);return false;}
 active=*g;running=true;paused=dbg=fast=false;slot=0;
 if(!hgb_save_path(save_path,sizeof save_path,&cfg,g,&gb)||!hgb_load_save(&gb,save_path)){running=false;msg("SAVE LOAD FAILED - ORIGINAL NOT CHANGED");return false;}
 for(unsigned i=0;i<lib.count;i++)if(!strcmp(lib.game[i].path,g->path)){lib.game[i].recent=(unsigned)time(NULL);hgb_library_save_meta(&lib,&cfg);break;}
 screen=4;notice_frames=0;return true;
}
static void select_browse(void){
 if(!entry_count)return;
 HgbEntry *e=&entries[bs];
 if(e->directory){snprintf(browse_path,sizeof browse_path,"%s",e->path);browse_update();return;}
 if(choose==CH_ROM){HgbGame g;if(hgb_game_info(&g,e->path))launch(&g);else msg("SELECT A GB OR GBC ROM");}
 else if(choose==CH_DMG||choose==CH_CGB){FILE *f=fopen(e->path,"rb");if(!f){msg("CANNOT OPEN BIOS");return;}fseek(f,0,SEEK_END);long sz=ftell(f);fclose(f);if(sz!=(choose==CH_DMG?256:2304)){msg("INCORRECT BIOS SIZE");return;}snprintf(choose==CH_DMG?cfg.dmg:cfg.cgb,HGB_PATH,"%s",e->path);persist();screen=1;}
}
static void use_dir(void){
 if(choose==CH_DIR){if(!hgb_add_dir(&cfg,browse_path)){msg("DIRECTORY LIMIT OR INVALID PATH");return;}persist();rescan();screen=2;}
 else if(choose>=CH_SAVE){char *dst=choose==CH_SAVE?cfg.saves:choose==CH_STATE?cfg.states:cfg.shots;snprintf(dst,HGB_PATH,"%s",browse_path);persist();screen=1;}
}
static const char *value(unsigned i){switch(i){case 4:return boots[cfg.boot];case 5:return models[cfg.model];case 6:return scales[cfg.scale];case 7:return palettes[cfg.palette];case 8:return cfg.correction?"ON":"OFF";case 9:return cfg.recursive?"ON":"OFF";case 10:return cfg.alongside?"ON":"OFF";case 14:return cfg.fast==4?"4X":"2X";case 15:{static char b[8];snprintf(b,sizeof b,"%u%%",cfg.volume);return b;}default:return ">";}}
static void settings_action(unsigned i){
 switch(i){
  case 0:screen=2;bs=bo=0;return;case 1:browse_start(CH_ROM);return;case 2:browse_start(CH_DMG);return;case 3:browse_start(CH_CGB);return;
  case 4:cfg.boot=(cfg.boot+1)%3;break;case 5:cfg.model=(cfg.model+1)%3;break;case 6:cfg.scale=(cfg.scale+1)%4;break;case 7:cfg.palette=(cfg.palette+1)%3;break;
  case 8:cfg.correction^=1;break;case 9:cfg.recursive^=1;rescan();break;case 10:cfg.alongside^=1;break;
  case 11:browse_start(CH_SAVE);return;case 12:browse_start(CH_STATE);return;case 13:browse_start(CH_SHOT);return;
  case 14:cfg.fast=cfg.fast==2?4:2;break;case 15:cfg.volume=cfg.volume>=100?0:((cfg.volume/25)+1)*25;break;case 16:rescan();msg("LIBRARY REFRESHED");return;default:screen=0;return;
 }persist();
}
static void quick_action(unsigned i){
 char p[HGB_PATH],name[80];
 switch(i){
 case 0:screen=4;paused=dbg;break;
 case 1:fast=!fast;screen=4;paused=dbg;break;
 case 2:if(hgb_state_path(p,sizeof p,&cfg,&gb,slot)&&hgb_save_state(&gb,p))msg("STATE SAVED");else msg("STATE SAVE FAILED");break;
 case 3:if(hgb_state_path(p,sizeof p,&cfg,&gb,slot)&&hgb_load_state(&gb,p))msg("STATE LOADED");else msg("NO COMPATIBLE STATE");break;
 case 4:slot=(slot+1)%10;break;
 case 5:snprintf(name,sizeof name,"%08" PRIX32 "-%lu.ppm",gb.cart.crc,(unsigned long)time(NULL));if(hgb_join(p,sizeof p,cfg.shots,name)&&hgb_screenshot(&gb,p))msg("SCREENSHOT SAVED");else msg("SCREENSHOT FAILED");break;
 case 6:dbg=!dbg;screen=4;paused=dbg;break;
 case 7:cfg.scale=(cfg.scale+1)%4;persist();break;
 case 8:if(save_game()){hgb_reset(&gb,gb.boot_size!=0);screen=4;paused=false;}break;
 case 9:if(save_game()){running=false;paused=false;screen=0;filter_games();}break;
 }
}
static bool draw_cover(const HgbGame *g){
 if(strcmp(cover_path,g->path)){free(cover_rgb);cover_rgb=NULL;snprintf(cover_path,sizeof cover_path,"%s",g->path);hgb_cover_load(&cfg,g,&cover_rgb,&cover_w,&cover_h);}
 if(!cover_rgb)return false;
 unsigned w=84,h=112;
 if((uint64_t)cover_w*h>(uint64_t)cover_h*w)h=cover_h*w/cover_w;else w=cover_w*h/cover_h;
 if(!w||!h)return false;
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){const uint8_t *p=cover_rgb+3*((y*cover_h/h)*cover_w+x*cover_w/w);rect(top,22+(84-w)/2+x,69+(112-h)/2+y,1,1,(p[0]<<16)|(p[1]<<8)|p[2]);}
 return true;
}
static void draw_list(void){
 header(top,"HORIZONGB " HGB_BUILD_LABEL);txt(top,10,37,1,GOLD,"GAME BOY / GAME BOY COLOR");
 rect(top,10,56,380,138,CARD);
 if(nvisible){HgbGame *g=&lib.game[visible[sel]];rect(top,20,67,88,116,INSET);if(!draw_cover(g)){rect(top,33,79,62,73,g->color?0x5f76a7:0x839763);rect(top,40,86,48,43,BG);txt(top,45,99,2,BLUE,g->color?"GBC":"GB");rect(top,48,157,33,4,MUTED);}
  txt(top,121,69,1,g->color?BLUE:GOLD,g->color?"GAME BOY COLOR":"GAME BOY");txt(top,121,87,2,WHITE,g->name);txt(top,121,115,1,MUTED,g->title);txt(top,121,135,1,g->favorite?GOLD:MUTED,g->favorite?"* FAVOURITE":"Y - ADD FAVOURITE");txt(top,121,153,1,BLUE,"A - PLAY");
 }else{txt(top,22,87,2,WHITE,"YOUR LIBRARY");txt(top,22,116,1,MUTED,"ADD ROM DIRECTORIES IN SETTINGS.");txt(top,22,132,1,MUTED,"OR OPEN A ROM FROM THE SD CARD.");}
 char b[60];snprintf(b,sizeof b,"%u GAMES  /  %u DIRECTORIES",lib.count,cfg.ndirs);txt(top,10,208,1,MUTED,b);txt(top,306,208,1,BLUE,"V0.0.1");
 header(bot,filters[filter]);
 for(unsigned i=0;i<ROWS&&i+scroll<nvisible;i++){unsigned v=i+scroll;HgbGame *g=&lib.game[visible[v]];button(bot,8,31+i*21,304,19,g->name,v==sel);if(g->favorite)txt(bot,298,37+i*21,1,GOLD,"*");}
 txt(bot,9,206,1,MUTED,"L/R FILTER  Y FAVOURITE  X SETTINGS");txt(bot,9,220,1,BLUE,"A PLAY  SELECT BROWSE  START EXIT");
}
static void draw_settings(unsigned so){
 header(top,"SETTINGS");txt(top,12,39,2,WHITE,"MAKE IT YOURS");txt(top,12,69,1,MUTED,"ROM LIBRARY, BIOS, DISPLAY AND STORAGE");
 rect(top,12,94,376,100,CARD);
 txt(top,20,105,1,BLUE,setting_names[settings_sel]);
 txt(top,20,126,1,WHITE,value(settings_sel));
 if(settings_sel==2||settings_sel==3)txt(top,20,150,1,MUTED,settings_sel==2?cfg.dmg:cfg.cgb);
 txt(top,12,211,1,MUTED,"A SELECT / CHANGE     B BACK");
 header(bot,"SETTINGS");
 for(unsigned i=0;i<ROWS&&i+so<SET_COUNT;i++){unsigned v=i+so;button(bot,8,31+i*21,304,19,setting_names[v],v==settings_sel);txt(bot,222,37+i*21,1,BLUE,value(v));}
 txt(bot,9,211,1,MUTED,"UP/DOWN OR TOUCH TO SELECT");
}
static void draw_browser(void){
 header(top,screen==2?"ROM DIRECTORIES":"SD CARD BROWSER");
 txt(top,10,45,1,BLUE,screen==2?"MANAGE YOUR SCAN LOCATIONS":browse_path);
 rect(top,10,66,380,141,CARD);
 if(screen==2){txt(top,18,80,2,WHITE,"MULTIPLE FOLDERS");txt(top,18,108,1,MUTED,"X ADD FOLDER");txt(top,18,124,1,MUTED,"Y REMOVE SELECTED LOCATION");txt(top,18,140,1,MUTED,"REMOVING A LOCATION DOES NOT DELETE FILES.");}
 else{txt(top,18,80,2,WHITE,"CHOOSE A LOCATION");txt(top,18,108,1,MUTED,"A OPEN FOLDER / FILE");txt(top,18,124,1,MUTED,"B PARENT FOLDER");txt(top,18,140,1,MUTED,choose==CH_ROM||choose==CH_DMG||choose==CH_CGB?"SELECT A FILE TO CONTINUE":"X USE CURRENT FOLDER");txt(top,18,156,1,MUTED,"START CANCEL");}
 header(bot,screen==2?"ROM FOLDERS":"BROWSE");
 if(screen==2){for(unsigned i=0;i<ROWS&&i+bo<cfg.ndirs;i++)button(bot,8,31+i*21,304,19,cfg.romdirs[i+bo],i+bo==bs);txt(bot,9,211,1,BLUE,"X ADD  Y REMOVE  B BACK");}
 else{for(unsigned i=0;i<ROWS&&i+bo<entry_count;i++){HgbEntry *e=&entries[i+bo];button(bot,8,31+i*21,304,19,e->name,i+bo==bs);txt(bot,278,37+i*21,1,e->directory?GOLD:BLUE,e->directory?"DIR":"FILE");}if(!entry_count)txt(bot,12,48,1,MUTED,"NO ENTRIES");txt(bot,9,211,1,BLUE,"A OPEN  B UP  X USE  START CANCEL");}
}
// Keep a source image per physical framebuffer. A given buffer typically
// contains the frame from two presentations ago, not the preceding frame.
typedef struct {
    uint8_t *address;
    uint16_t pixels[160*144];
    unsigned scale, tag;
} GameBuffer;
static GameBuffer game_buffers[2];

static void invalidate_game(void){
    game_buffers[0].address = game_buffers[1].address = NULL;
}

static inline uint8_t *store_bgr(uint8_t *dst, uint32_t rgb){
    *dst++ = rgb;
    *dst++ = rgb >> 8;
    *dst++ = rgb >> 16;
    return dst;
}

// The 3DS framebuffer runs bottom to top within each column. For a
// 144-to-240 stretch, each reversed triplet expands to A B B C C.
static void render_block(unsigned x, unsigned y, unsigned w, unsigned h){
    unsigned left = (400-w)/2;
    unsigned bottom = (240-h)/2 + (144-y-24)*h/144;
    unsigned x0 = (x*w+159)/160;
    unsigned bytes = h==144 ? 72 : 120;
    for(unsigned sx=x; sx<x+16; ++sx){
        unsigned x1 = ((sx+1)*w+159)/160;
        uint8_t *start = top.p + ((left+x0)*240+bottom)*3;
        uint8_t *dst = start;
        const uint16_t *src = &gb.ppu.pixels[y*160+sx];
        if(h==144){
            for(int r=23; r>=0; --r)
                dst=store_bgr(dst,color_lut[src[r*160]&32767]);
        }else{
            for(int r=23; r>=2; r-=3){
                unsigned a=color_lut[src[r*160]&32767];
                unsigned b=color_lut[src[(r-1)*160]&32767];
                unsigned c=color_lut[src[(r-2)*160]&32767];
                dst=store_bgr(dst,a);
                dst=store_bgr(dst,b);
                dst=store_bgr(dst,b);
                dst=store_bgr(dst,c);
                dst=store_bgr(dst,c);
            }
        }
        for(unsigned dx=1; dx<x1-x0; ++dx)
            memcpy(start+dx*720,start,bytes);
        x0=x1;
    }
}

static void draw_game(void){
 if(dbg){
  invalidate_game();
  rect(top,0,0,400,240,0);
  header(top,"VRAM BANK 0");for(int t=0;t<384;t++){int ox=12+(t%24)*16,oy=32+(t/24)*12;for(int y=0;y<8;y++)for(int x=0;x<8;x++){int a=t*16+y*2,n=((gb.vram[0][a]>>(7-x))&1)|(((gb.vram[0][a+1]>>(7-x))&1)<<1);rect(top,ox+x,oy+y,1,1,0xffffffu-(unsigned)n*0x555555u);}}return;
 }
 static const unsigned widths[]={160,267,320,400};
 unsigned w=widths[cfg.scale], h=cfg.scale ? 240 : 144;
 unsigned tag=(gb.model==HGB_CGB?16:0)|cfg.palette|(cfg.correction<<2);
 if(tag!=lut_tag){
     lut_tag=tag;
     for(unsigned i=0;i<32768;i++)
         color_lut[i]=hgb_display_color(i,gb.model==HGB_CGB,cfg.palette,cfg.correction);
 }
 GameBuffer *buf=&game_buffers[0];
 if(buf->address && buf->address!=top.p) buf=&game_buffers[1];
 bool redraw = buf->address!=top.p || buf->scale!=cfg.scale || buf->tag!=tag;
 if(redraw){
     if(buf->address!=top.p || buf->scale!=cfg.scale)
         memset(top.p,0,400*240*3);
     buf->address=top.p;
     buf->scale=cfg.scale;
     buf->tag=tag;
 }
 for(unsigned y=0;y<144;y+=24){
     const uint16_t *src=gb.ppu.pixels+y*160;
     uint16_t *old=buf->pixels+y*160;
     if(!redraw && !memcmp(old,src,24*160*2)) continue;
     for(unsigned x=0;x<160;x+=16){
         if(!redraw){
             unsigned r=0;
             while(r<24 && !memcmp(old+x+r*160,src+x+r*160,32)) ++r;
             if(r==24) continue;
         }
         render_block(x,y,w,h);
     }
     memcpy(old,src,24*160*2);
 }
}
static const char *quick[]={"RESUME","FAST FORWARD","SAVE STATE","LOAD STATE","CHANGE SLOT","SCREENSHOT","DEVELOPER VIEW","DISPLAY SCALE","RESET GAME","EXIT TO LIBRARY"};
static void draw_quick(void){
 header(bot,dbg?"DEVELOPER":"QUICK MENU");char b[100];snprintf(b,sizeof b,"%.80s / %s",active.name,gb.cgb_mode?"CGB":"DMG");txt(bot,9,34,1,WHITE,b);
 if(dbg){
  snprintf(b,sizeof b,"AF %02X%02X BC %02X%02X DE %02X%02X",gb.cpu.a,gb.cpu.f,gb.cpu.b,gb.cpu.c,gb.cpu.d,gb.cpu.e);txt(bot,9,56,1,BLUE,b);
  snprintf(b,sizeof b,"HL %02X%02X SP %04X PC %04X",gb.cpu.h,gb.cpu.l,gb.cpu.sp,gb.cpu.pc);txt(bot,9,70,1,BLUE,b);
  snprintf(b,sizeof b,"LY %02X STAT %02X ROM BANK %03X",hgb_peek(&gb,0xff44),hgb_peek(&gb,0xff41),gb.cart.bank);txt(bot,9,84,1,MUTED,b);
  txt(bot,9,108,1,WHITE,"A STEP INSTRUCTION   X STEP FRAME");txt(bot,9,124,1,MUTED,"B RETURN TO GAME");return;
 }
 for(unsigned i=0;i<10;i++)button(bot,8+(i%2)*156,49+(i/2)*27,148,24,quick[i],screen==5&&quick_sel==i);
 snprintf(b,sizeof b,"SLOT %u  %s  %s  " HGB_BUILD_LABEL,slot+1,fast?"FAST":"NORMAL",paused?"PAUSED":"PLAYING");txt(bot,9,190,1,BLUE,b);
 txt(bot,9,208,1,MUTED,"TOUCH OR L+R FOR QUICK MENU");
}
static uint8_t *profile_drawn[2];
static void draw_quick_cached(void)
{
    // Developer information must remain live.
    if (dbg) {
        bottom_cache_valid = false;
        draw_quick();
        return;
    }

    bool changed =
    !bottom_cache_valid ||
    cached_screen != screen ||
    cached_slot != slot ||
    cached_quick_sel != quick_sel ||
    cached_fast != fast ||
    cached_paused != paused ||
    cached_cgb != gb.cgb_mode;

    if (changed) {
        // Temporarily redirect rendering to the cache.
        Surface original = bot;

        bot = (Surface){
            bottom_cache,
            320,
            240
        };

        draw_quick();

        // Restore the actual hardware framebuffer.
        bot = original;

        cached_screen = screen;
        cached_slot = slot;
        cached_quick_sel = quick_sel;
        cached_fast = fast;
        cached_paused = paused;
        cached_cgb = gb.cgb_mode;

        bottom_cache_valid = true;
    }

    static uint8_t *painted[2];
    static bool had_notice[2];
    if(changed){
        painted[0]=painted[1]=NULL;
        profile_drawn[0]=profile_drawn[1]=NULL;
    }
    unsigned slot_index = painted[0] && painted[0]!=bot.p;
    if(painted[slot_index]!=bot.p){
        memcpy(bot.p,bottom_cache,sizeof bottom_cache);
        painted[slot_index]=bot.p;
    }else if(had_notice[slot_index] && !notice_frames){
        // Only the last 13 rows were obscured by the notice.
        for(unsigned x=0;x<320;x++)
            memcpy(bot.p+x*720,bottom_cache+x*720,13*3);
    }
    had_notice[slot_index]=notice_frames>0;
}
static unsigned audio_gaps;
static bool audio_started;
enum { AUDIO_SLOTS=3, AUDIO_BLOCK=1024, AUDIO_PRIME=1536 };
static ndspWaveBuf wave[AUDIO_SLOTS];static int16_t *audio;static bool dsp;
static void audio_init(void){
 if(R_FAILED(ndspInit()))return;
 audio=linearAlloc(AUDIO_SLOTS*AUDIO_BLOCK*2*sizeof(int16_t));if(!audio){ndspExit();return;}
 dsp=true;ndspSetOutputMode(NDSP_OUTPUT_STEREO);ndspChnReset(0);ndspChnSetInterp(0,NDSP_INTERP_LINEAR);ndspChnSetRate(0,HGB_AUDIO_RATE);ndspChnSetFormat(0,NDSP_FORMAT_STEREO_PCM16);
 memset(wave,0,sizeof wave);
 for(int i=0;i<AUDIO_SLOTS;i++)wave[i].data_vaddr=audio+i*AUDIO_BLOCK*2;
}
static void audio_clear(void){audio_started=false;if(dsp){ndspChnWaveBufClear(0);}gb.apu.rd=gb.apu.wr;}
static void audio_pump(void){
 if(!dsp||fast||paused){audio_started=false;gb.apu.rd=gb.apu.wr;return;}
 // Keep about three emulated frames available when starting playback.
 // Each slot holds up to 1024 stereo samples. Send the whole available
 // frame instead of stranding the tail until another 512 samples arrive.
 bool busy=false;
 for(int i=0;i<AUDIO_SLOTS;i++){
  unsigned state=wave[i].status;
  if(state!=NDSP_WBUF_FREE && state!=NDSP_WBUF_DONE) busy=true;
 }
 unsigned ready=(gb.apu.wr+HGB_AUDIO_CAP-gb.apu.rd)%HGB_AUDIO_CAP;
 if(!busy && audio_started){
  audio_started=false;
  audio_gaps++;
 }
 if(!busy && ready<AUDIO_PRIME) return;
 for(int i=0;i<AUDIO_SLOTS && ready;i++){
  unsigned state=wave[i].status;
  if(state!=NDSP_WBUF_FREE && state!=NDSP_WBUF_DONE) continue;
  int16_t *p=audio+i*AUDIO_BLOCK*2;
  unsigned n=hgb_audio_read(&gb,p,ready>AUDIO_BLOCK?AUDIO_BLOCK:ready);
  if(!n) break;
  if(cfg.volume!=100){
   for(unsigned j=0;j<n*2;j++)p[j]=(int16_t)((int)p[j]*(int)cfg.volume/100);
  }
  wave[i].nsamples=n;
  DSP_FlushDataCache(p,n*4);
  ndspChnWaveBufAdd(0,&wave[i]);
  ready-=n;
  audio_started=true;
 }
}
static unsigned settings_off;
// HGB_FRAME_PROFILER
#ifdef __3DS__
#define HGB_HZ ((uint64_t)SYSCLOCK_ARM11)
static inline uint64_t prof_now(void){ return svcGetSystemTick(); }
#else
#define HGB_HZ 1000000000ULL
static inline uint64_t prof_now(void){ return osGetTime()*1000000ULL; }
#endif
enum { P_CORE, P_TOP, P_BOT, P_AUDIO, P_FLUSH, P_WAIT, P_COUNT };
static uint64_t prof_ticks[P_COUNT], prof_start;
static unsigned perf_frames;
static char prof_text[3][80] = {"MEASURING"};

static void prof_finish(bool playing){
    uint64_t now = prof_now();
    if(playing && prof_start){
        uint64_t elapsed = now - prof_start;
        if(elapsed < HGB_HZ || !perf_frames) return;
        unsigned fps10 = (unsigned)((perf_frames*10ULL*HGB_HZ + elapsed/2)/elapsed);
        unsigned ms[P_COUNT];
        uint64_t divisor = HGB_HZ * perf_frames;
        for(unsigned i=0; i<P_COUNT; ++i)
            ms[i] = (unsigned)((prof_ticks[i]*100000ULL + divisor/2)/divisor);
        profile_drawn[0]=profile_drawn[1]=NULL;
        snprintf(prof_text[0], sizeof prof_text[0],
            "FPS %u.%u SPEED %u%% CORE %u.%02u", fps10/10, fps10%10,
            (fps10*1000u+2986u)/5973u, ms[P_CORE]/100, ms[P_CORE]%100);
        snprintf(prof_text[1], sizeof prof_text[1],
            "TOP %u.%02u BOT %u.%02u AUD %u.%02u",
            ms[P_TOP]/100, ms[P_TOP]%100, ms[P_BOT]/100, ms[P_BOT]%100,
            ms[P_AUDIO]/100, ms[P_AUDIO]%100);
        snprintf(prof_text[2], sizeof prof_text[2],
            "FLUSH %u.%02u WAIT %u.%02u GAP %u",
            ms[P_FLUSH]/100, ms[P_FLUSH]%100, ms[P_WAIT]/100, ms[P_WAIT]%100,audio_gaps);
    }else if(!playing && prof_start){
        strcpy(prof_text[0], "MEASURING");
        prof_text[1][0] = prof_text[2][0] = 0;
    }
    audio_gaps=0;
    prof_start = playing ? now : 0;
    perf_frames = 0;
    memset(prof_ticks, 0, sizeof prof_ticks);
}
// Pace simulation independently of LCD refresh. Limit catch-up after long
// stalls, and never run a second emulated frame to replace a missed swap.
static uint64_t pace_frame(uint64_t deadline){
    const uint64_t period=(HGB_HZ*HGB_FRAME_DOTS + HGB_CLOCK/2)/HGB_CLOCK;
    uint64_t now=prof_now();
    if(!deadline || now>deadline+period) deadline=now;
    if(now<deadline)
        svcSleepThread((int64_t)((deadline-now)*1000000000ULL/HGB_HZ));
    return deadline+period;
}

// The core owns its own image, so it can run during the preceding swap.
// Do not obtain or write either hardware buffer until both swaps complete.
// Consume an already signalled event before waiting for another refresh.
static void wait_for_buffers(void){
    while(gspIsPresentPending(GFX_TOP))
        gspWaitForEvent(GSPGPU_EVENT_VBlank0,false);
    while(gspIsPresentPending(GFX_BOTTOM))
        gspWaitForEvent(GSPGPU_EVENT_VBlank1,false);
}

static uint8_t keys(u32 k){return ((k&KEY_RIGHT)?HGB_RIGHT:0)|((k&KEY_LEFT)?HGB_LEFT:0)|((k&KEY_UP)?HGB_UP:0)|((k&KEY_DOWN)?HGB_DOWN:0)|((k&KEY_A)?HGB_A:0)|((k&KEY_B)?HGB_B:0)|((k&KEY_SELECT)?HGB_SELECT:0)|((k&KEY_START)?HGB_START:0);}
int main(void){
 gfxInitDefault();gfxSet3D(false);hgb_init(&gb);hgb_config_default(&cfg,ROOT);hgb_make_dirs(&cfg);hgb_config_load(&cfg);hgb_make_dirs(&cfg);persist();rescan();audio_init();
 if(!dsp)msg("AUDIO UNAVAILABLE - DSP FIRMWARE MAY BE MISSING");
 unsigned save_clock=0,repeat=0;
 uint64_t next_tick=0;
 bool pending_swap=false;
 while(aptMainLoop()&&!quit){
  if(screen==4 && !paused && !dbg && !fast){
      uint64_t start=prof_now();
      next_tick=pace_frame(next_tick);
      prof_ticks[P_WAIT]+=prof_now()-start;
  }else next_tick=0;
  hidScanInput();u32 down=hidKeysDown(),held=hidKeysHeld(),nav=down;
  if(held&(KEY_UP|KEY_DOWN)){if(++repeat>18&&repeat%5==0)nav|=held&(KEY_UP|KEY_DOWN);}else repeat=0;
  touchPosition t={0};if(down&KEY_TOUCH)hidTouchRead(&t);bool touch=(down&KEY_TOUCH)!=0;int lin=(t.py-31)/21;
  if(screen==0){
   if(nav&KEY_UP)move(&sel,&scroll,nvisible,-1);
   if(nav&KEY_DOWN)move(&sel,&scroll,nvisible,1);
   if(down&KEY_L){filter=(filter+4)%5;filter_games();}if(down&KEY_R){filter=(filter+1)%5;filter_games();}
   if(touch&&t.py>=31&&t.py<199&&lin>=0&&(unsigned)lin+scroll<nvisible){unsigned v=scroll+lin;if(v==sel)launch(&lib.game[visible[sel]]);else sel=v;}
   if((down&KEY_A)&&nvisible)launch(&lib.game[visible[sel]]);
   if((down&KEY_Y)&&nvisible){HgbGame *g=&lib.game[visible[sel]];g->favorite=!g->favorite;hgb_library_save_meta(&lib,&cfg);if(filter==3)filter_games();}
   if(down&KEY_X){screen=1;settings_sel=settings_off=0;}if(down&KEY_SELECT)browse_start(CH_ROM);if(down&KEY_START)quit=true;
  }else if(screen==1){
   if(nav&KEY_UP)move(&settings_sel,&settings_off,SET_COUNT,-1);
   if(nav&KEY_DOWN)move(&settings_sel,&settings_off,SET_COUNT,1);
   if(touch&&t.py>=31&&t.py<199&&lin>=0&&(unsigned)lin+settings_off<SET_COUNT){settings_sel=settings_off+lin;settings_action(settings_sel);}
   else if(down&KEY_A)settings_action(settings_sel);else if(down&KEY_B)screen=0;
  }else if(screen==2||screen==3){
   unsigned n=screen==2?cfg.ndirs:entry_count;
   if(nav&KEY_UP)move(&bs,&bo,n,-1);
   if(nav&KEY_DOWN)move(&bs,&bo,n,1);
   if(touch&&t.py>=31&&t.py<199&&lin>=0&&(unsigned)lin+bo<n){if(bs==bo+(unsigned)lin&&screen==3)select_browse();else bs=bo+lin;}
   if(screen==2){if(down&KEY_X)browse_start(CH_DIR);else if((down&KEY_Y)&&cfg.ndirs){for(unsigned i=bs;i+1<cfg.ndirs;i++)memcpy(cfg.romdirs[i],cfg.romdirs[i+1],HGB_PATH);cfg.ndirs--;bs=bo=0;persist();rescan();}else if(down&KEY_B)screen=1;}
   else{if(down&KEY_A)select_browse();else if(down&KEY_B)browse_parent();else if((down&KEY_X)&&(choose==CH_DIR||choose>=CH_SAVE))use_dir();else if(down&KEY_START)screen=choose==CH_DIR?2:1;}
  }else if(screen==4){
   bool menu=(held&(KEY_L|KEY_R))==(KEY_L|KEY_R)&&(down&(KEY_L|KEY_R));
   if(menu){screen=5;paused=true;quick_sel=0;audio_clear();}
   else if(dbg){if(down&KEY_A)hgb_step(&gb);if(down&KEY_X)hgb_run_frame(&gb);if(down&KEY_B){dbg=false;paused=false;}}
   else if(touch&&t.py>=49&&t.py<184){unsigned i=((t.py-49)/27)*2+(t.px>=160);if(i<10){quick_sel=i;screen=5;paused=true;audio_clear();quick_action(i);}}
   else if(!paused){
    hgb_set_keys(&gb,keys(held));
    uint64_t begin=prof_now();
    for(unsigned i=0;i<(fast ? cfg.fast : 1);i++){
        hgb_run_frame(&gb);
        perf_frames++;
    }
    prof_ticks[P_CORE]+=prof_now()-begin;
    if(gb.cpu.locked){paused=true;screen=5;msg(gb.error);}
    if(++save_clock>=600){save_clock=0;if(gb.cart.dirty)save_game();}
    uint64_t audio_begin = prof_now();
    audio_pump();
    prof_ticks[P_AUDIO] += prof_now() - audio_begin;
   }
  }else if(screen==5){
   if(nav&KEY_UP)quick_sel=(quick_sel+8)%10;
   if(nav&KEY_DOWN)quick_sel=(quick_sel+2)%10;
   if(down&KEY_LEFT)quick_sel=(quick_sel+9)%10;
   if(down&KEY_RIGHT)quick_sel=(quick_sel+1)%10;
   if(touch&&t.py>=49&&t.py<184){unsigned i=((t.py-49)/27)*2+(t.px>=160);if(i<10)quick_action(i);}
   else if(down&KEY_A)quick_action(quick_sel);else if(down&KEY_B){screen=4;paused=dbg;}
  }
  if(pending_swap){
      uint64_t wait_begin=prof_now();
      wait_for_buffers();
      prof_ticks[P_WAIT]+=prof_now()-wait_begin;
  }
  top=(Surface){gfxGetFramebuffer(GFX_TOP,GFX_LEFT,NULL,NULL),400,240};bot=(Surface){gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL),320,240};
  if(screen<4) invalidate_game();
  if (screen == 0) {
      bottom_cache_valid = false;
      draw_list();
  }
  else if (screen == 1) {
      bottom_cache_valid = false;
      draw_settings(settings_off);
  }
  else if (screen == 2 || screen == 3) {
      bottom_cache_valid = false;
      draw_browser();
  }
  else {
      uint64_t render_begin = prof_now();
      draw_game();
      prof_ticks[P_TOP] += prof_now() - render_begin;
      render_begin = prof_now();
      draw_quick_cached();
      prof_ticks[P_BOT] += prof_now() - render_begin;
  }
  if(notice_frames>0){notice_frames--;rect(bot,0,227,320,13,0x532b2b);txt(bot,4,230,1,RED,notice);}
  bool profiling = screen == 4 && !dbg && !paused && !fast;
  if(profiling && profile_drawn[0]!=bot.p && profile_drawn[1]!=bot.p){
      profile_drawn[profile_drawn[0]!=NULL]=bot.p;
      rect(bot, 0, 198, 320, 29, BG);
      txt(bot, 9, 199, 1, GOLD, prof_text[0]);
      txt(bot, 9, 208, 1, BLUE, prof_text[1]);
      txt(bot, 9, 217, 1, WHITE, prof_text[2]);
  }
  uint64_t present_begin = prof_now();
  gfxFlushBuffers();
  gfxSwapBuffers();
  prof_ticks[P_FLUSH] += prof_now() - present_begin;
  pending_swap=profiling;
  if(!pending_swap) gspWaitForVBlank();
  prof_finish(profiling);
 }
 if(pending_swap) wait_for_buffers();
 if(running)save_game();
 persist();if(dsp){ndspChnWaveBufClear(0);ndspExit();linearFree(audio);}free(cover_rgb);hgb_destroy(&gb);gfxExit();return 0;
}
