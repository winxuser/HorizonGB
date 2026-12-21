// Compare two builds with identical ROMs and inputs. Stream pixels and stereo PCM.
#include "hgb.h"
#include <stdio.h>
#include <stdlib.h>

static Hgb gb;
int main(int argc, char **argv){
    if(argc != 3) return 2;
    hgb_init(&gb);
    if(!hgb_load(&gb,argv[1],HGB_AUTO,HGB_BOOT_SKIP,NULL,NULL)) return 1;
    int count=atoi(argv[2]);
    for(int i=0;i<count;i++){
        unsigned keys=0;
        if(i>=300 && i%90<5) keys=(i/90)%2 ? HGB_START : HGB_A;
        hgb_set_keys(&gb,keys);
        hgb_run_frame(&gb);
        if(gb.cpu.locked) return 1;
        int16_t pcm[2048];
        unsigned n=hgb_audio_read(&gb,pcm,1024);
        fwrite(&gb.dots,sizeof gb.dots,1,stdout);
        fwrite(&gb.cpu.pc,sizeof gb.cpu.pc,1,stdout);
        fwrite(gb.ppu.pixels,sizeof gb.ppu.pixels,1,stdout);
        fwrite(&n,sizeof n,1,stdout);
        fwrite(pcm,sizeof *pcm,2*n,stdout);
    }
    hgb_destroy(&gb);
    return fflush(stdout)==EOF || ferror(stdout);
}
