#ifndef MOCK_3DS_H
#define MOCK_3DS_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint32_t u32;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint64_t u64;
typedef struct {u16 px,py;} touchPosition;
enum {GFX_TOP,GFX_BOTTOM,GFX_LEFT=0};
enum {KEY_A=1,KEY_B=2,KEY_SELECT=4,KEY_START=8,KEY_RIGHT=16,KEY_LEFT=32,KEY_UP=64,KEY_DOWN=128,KEY_R=256,KEY_L=512,KEY_X=1024,KEY_Y=2048,KEY_TOUCH=1<<20};
enum {NDSP_WBUF_FREE,NDSP_WBUF_QUEUED,NDSP_WBUF_PLAYING,NDSP_WBUF_DONE};
enum {NDSP_OUTPUT_STEREO,NDSP_INTERP_LINEAR,NDSP_FORMAT_STEREO_PCM16};
typedef struct {void *data_vaddr;u32 nsamples,status;} ndspWaveBuf;
#define R_FAILED(r) ((r)<0)
void gfxInitDefault(void);void gfxSet3D(bool);void gfxExit(void);void gfxFlushBuffers(void);void gfxSwapBuffers(void);void gspWaitForVBlank(void);u8 *gfxGetFramebuffer(int,int,u16*,u16*);
int ndspInit(void);void ndspExit(void);void ndspSetOutputMode(int);void ndspChnReset(int);void ndspChnSetInterp(int,int);void ndspChnSetRate(int,float);void ndspChnSetFormat(int,int);void ndspChnWaveBufClear(int);void ndspChnWaveBufAdd(int,ndspWaveBuf*);void DSP_FlushDataCache(void*,u32);void *linearAlloc(size_t);void linearFree(void*);
bool aptMainLoop(void);void hidScanInput(void);u32 hidKeysDown(void);u32 hidKeysHeld(void);void hidTouchRead(touchPosition*);u64 osGetTime(void);
enum { GSPGPU_EVENT_VBlank0, GSPGPU_EVENT_VBlank1 };
bool gspIsPresentPending(unsigned screen);
void gspWaitForEvent(int event,bool next);
void svcSleepThread(int64_t ns);
#endif
