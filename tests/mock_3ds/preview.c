#define main horizon_main
#include "../../source/platform/3ds.c"
#undef main
static uint8_t tp[400*240*3],bp[320*240*3];
void gfxInitDefault(void){}void gfxSet3D(bool b){(void)b;}void gfxExit(void){}void gfxFlushBuffers(void){}void gfxSwapBuffers(void){}void gspWaitForVBlank(void){}u8 *gfxGetFramebuffer(int a,int b,u16*c,u16*d){(void)b;(void)c;(void)d;return a==GFX_TOP?tp:bp;}
int ndspInit(void){return -1;}void ndspExit(void){}void ndspSetOutputMode(int n){(void)n;}void ndspChnReset(int n){(void)n;}void ndspChnSetInterp(int n,int k){(void)n;(void)k;}void ndspChnSetRate(int n,float k){(void)n;(void)k;}void ndspChnSetFormat(int n,int k){(void)n;(void)k;}void ndspChnWaveBufClear(int n){(void)n;}void ndspChnWaveBufAdd(int n,ndspWaveBuf*b){(void)n;b->status=NDSP_WBUF_QUEUED;}void DSP_FlushDataCache(void*p,u32 n){(void)p;(void)n;}void *linearAlloc(size_t n){return malloc(n);}void linearFree(void*p){free(p);}
bool aptMainLoop(void){return false;}void hidScanInput(void){}u32 hidKeysDown(void){return 0;}u32 hidKeysHeld(void){return 0;}void hidTouchRead(touchPosition*p){(void)p;}static u64 mock_ns;
static unsigned pending[2], waits[2];
u64 osGetTime(void){return mock_ns/1000000ULL;}
void svcSleepThread(int64_t ns){mock_ns+=ns;}
bool gspIsPresentPending(unsigned screen){return pending[screen]!=0;}
void gspWaitForEvent(int event,bool next){
    (void)next;
    waits[event]++;
    if(pending[event]) pending[event]--;
}
#ifndef DISPLAY_TEST
static void dump(Surface s,const char *name){FILE*f=fopen(name,"wb");fprintf(f,"P6\n%d %d\n255\n",s.w,s.h);for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){uint8_t *p=s.p+3*(x*s.h+s.h-y-1);fputc(p[2],f);fputc(p[1],f);fputc(p[0],f);}fclose(f);}
int main(void){
 top=(Surface){tp,400,240};bot=(Surface){bp,320,240};
 hgb_init(&gb);hgb_config_default(&cfg,"build/test-library");
 const char *names[]={"Horizon Color Demo","Horizon Mono Demo","Pixel Laboratory","Tile Test Suite","Audio Test"};lib.count=5;
 for(unsigned i=0;i<lib.count;i++){snprintf(lib.game[i].name,sizeof lib.game[i].name,"%s",names[i]);snprintf(lib.game[i].title,sizeof lib.game[i].title,"HORIZON DEMO");lib.game[i].color=i==0||i==2;lib.game[i].favorite=i==0;}
 filter_games();draw_list();dump(top,"build/library-top.ppm");dump(bot,"build/library-bottom.ppm");
 if(!hgb_load(&gb,"build/demo.gbc",HGB_AUTO,HGB_BOOT_SKIP,NULL,NULL))return 1;
 hgb_run_frame(&gb);hgb_run_frame(&gb);
 active=lib.game[0];running=true;paused=true;screen=5;draw_game();draw_quick();dump(top,"build/game-top.ppm");dump(bot,"build/game-bottom.ppm");hgb_destroy(&gb);
 return 0;
}
#endif
