#include <assert.h>
#include <stdio.h>
#include <time.h>
#define DISPLAY_TEST
#include "preview.c"

static uint8_t frames[2][400*240*3], lower[2][320*240*3];
static uint8_t expected[400*240*3], expected_lower[320*240*3];
static unsigned seed=567;
static unsigned random_u(void){ seed=1664525u*seed+1013904223u; return seed; }

static void check_top(void){
    static const int widths[]={160,267,320,400};
    int w=widths[cfg.scale],h=cfg.scale?240:144;
    memset(expected,0,sizeof expected);
    for(int x=0;x<w;x++) for(int y=0;y<h;y++){
        int i=(y*144/h)*160+x*160/w;
        uint32_t c=hgb_display_color(gb.ppu.pixels[i]&32767,gb.model==HGB_CGB,cfg.palette,cfg.correction);
        unsigned offset=3*((x+(400-w)/2)*240+239-(240-h)/2-y);
        expected[offset]=c;
        expected[offset+1]=c>>8;
        expected[offset+2]=c>>16;
    }
    assert(!memcmp(expected,top.p,sizeof expected));
}
int main(int argc,char **argv){
    if(argc==2){
        FILE *f=fopen(argv[1],"rb");
        assert(f);
        uint64_t dots;
        uint16_t pc;
        unsigned n,count=0;
        cfg.scale=1;
        gb.model=HGB_DMG;
        clock_t elapsed=0;
        while(fread(&dots,sizeof dots,1,f)){
            assert(fread(&pc,sizeof pc,1,f)==1);
            assert(fread(gb.ppu.pixels,sizeof gb.ppu.pixels,1,f)==1);
            assert(fread(&n,sizeof n,1,f)==1);
            assert(!fseek(f,n*4,SEEK_CUR));
            top=(Surface){frames[count%2],400,240};
            clock_t start=clock();
            draw_game();
            elapsed+=clock()-start;
            if(count%50==0) check_top();
            count++;
        }
        printf("%u frames %.2f ms CPU time in draw_game\n",count,elapsed*1000.0/CLOCKS_PER_SEC);
        fclose(f);
        return 0;
    }
    for(unsigned i=0;i<512;i++){
        top=(Surface){frames[i%2],400,240};
        bot=(Surface){lower[i%2],320,240};
        cfg.scale=(i/32)%4;
        cfg.palette=(i/17)%3;
        cfg.correction=(i/11)%2;
        gb.model=(i/53)%2?HGB_DMG:HGB_CGB;
        screen=i%31<4?5:4;
        paused=screen==5;
        if(i%23==0) for(int j=0;j<160*144;j++) gb.ppu.pixels[j]=random_u()>>16;
        if(i%5<3) gb.ppu.pixels[random_u()%(160*144)]^=random_u()>>16;
        if(i%59==0){dbg=true;draw_game();draw_quick_cached();dbg=false;}
        draw_game();
        check_top();
        notice_frames=i%19<7;
        draw_quick_cached();
        if(notice_frames) rect(bot,0,227,320,13,0x532b2b);
        Surface hw=bot;
        bot.p=expected_lower;
        draw_quick();
        if(notice_frames) rect(bot,0,227,320,13,0x532b2b);
        assert(!memcmp(hw.p,expected_lower,sizeof expected_lower));
        bot=hw;
    }
    static int16_t data[3*2048];
    audio=data;dsp=true;fast=paused=false;cfg.volume=100;
    for(unsigned i=0;i<8192;i++) gb.apu.audio[i]=(int16_t)(i-4096);
    gb.apu.wr=548;
    audio_pump();
    assert(!gb.apu.rd);
    gb.apu.wr=1097;
    audio_pump();
    assert(!gb.apu.rd);
    gb.apu.wr=1645;
    audio_pump();
    assert(gb.apu.rd==1645 && wave[0].nsamples==1024 && wave[1].nsamples==621);
    assert(!memcmp(data,gb.apu.audio,1645*4));
    gb.apu.wr=2194;
    audio_pump();
    assert(wave[2].nsamples==549 && !memcmp(data+4096,gb.apu.audio+3290,549*4));
    // Only 13 ms remain after a 37 ms delay. Queue the next frame in
    // the completed slot without disturbing the partially played one.
    wave[0].status=NDSP_WBUF_DONE;
    wave[1].status=NDSP_WBUF_DONE;
    wave[2].status=NDSP_WBUF_PLAYING;
    gb.apu.wr=2742;
    audio_pump();
    assert(!audio_gaps && wave[0].nsamples==548 && gb.apu.rd==2742);
    assert(!memcmp(data+4096,gb.apu.audio+3290,549*4));
    for(int i=0;i<3;i++) wave[i].status=NDSP_WBUF_DONE;
    gb.apu.wr=3290;
    audio_pump();
    assert(gb.apu.rd==2742 && audio_gaps==1);
    gb.apu.wr=4388;
    audio_pump();
    assert(gb.apu.rd==4388 && audio_gaps==1);
    // Startup and deliberate clears do not count as audio starvation.
    audio_clear();
    audio_pump();
    assert(audio_gaps==1);
    pending[0]=2;
    pending[1]=1;
    wait_for_buffers();
    wait_for_buffers();
    assert(waits[0]==2 && waits[1]==1);
    mock_ns=1000000000ULL;
    uint64_t deadline=pace_frame(0);
    assert(deadline==1016742706ULL);
    mock_ns+=8000000;
    deadline=pace_frame(deadline);
    assert(mock_ns==1016742706ULL);
    mock_ns=1040000000;
    deadline=pace_frame(deadline);
    assert(mock_ns==1040000000 && deadline==1050228118ULL);
    mock_ns=2000000000;
    assert(pace_frame(deadline)==2016742706ULL);
    puts("PASS: frame deadlines, swap waits and audio gap counting");
    puts("PASS: 512 dual-screen comparisons and mock audio queue recovery");
}
