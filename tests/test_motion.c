#include "../source/core/internal.h"
#include <assert.h>
#include <errno.h>
static Hgb a,b;
static unsigned char rom[32768];
static int fail;
int __real_rename(const char *,const char *);
int __wrap_rename(const char *src,const char *dst){
    if(fail && strstr(src,".tmp") && !strcmp(dst,"build/motion.sav")){
        --fail;
        errno=EEXIST;
        return -1;
    }
    return __real_rename(src,dst);
}
static void test_save(void){
    const char *file="build/motion.sav";
    uint8_t ram[]={1,2,3};
    HgbCart cart={.battery=true,.ram=ram,.ram_size=3};
    a.cart=cart;
    remove(file);
    assert(hgb_save(&a,file));
    fail=1;
    ram[0]=9;
    assert(hgb_save(&a,file) && !fail);
    fail=2;
    ram[0]=7;
    assert(!hgb_save(&a,file) && !fail);
    assert(hgb_load_save(&a,file) && ram[0]==9);
    assert(!rename(file,"build/motion.sav.hgb-prev"));
    assert(!hgb_load_save(&a,file) && !hgb_save(&a,file));
    assert(!remove("build/motion.sav.hgb-prev"));
}
int main(void){
    for(unsigned i=0;i<64;i++){
        hgb_init(&a);
        a.model=HGB_CGB;
        a.cart.rom=rom;a.cart.rom_size=sizeof rom;
        hgb_reset(&a,false);
        unsigned k=0x100;
        rom[k++]=0xf0;rom[k++]=0x44;
        if(i&1){rom[k++]=0xfe;rom[k++]=92;}
        else rom[k++]=0xbd;
        rom[k++]=(i&2)?0x28:0x20;
        rom[k++]=(i&1)?0xfa:0xfb;
        rom[k++]=0x18;rom[k++]=(i&1)?0xf8:0xf9;
        a.cpu.l=92;a.double_speed=(i&4)!=0;a.div=i*991;
        a.ppu.ly=(i&8)?153:92;
        a.ppu.dot=i*7;
        a.io[7]=(i&16)?6:0;
        a.io[5]=0xff;a.ie=(i&32)?5:0;
        b=a;
        hgb_run_frame(&a);
        while(b.dots<HGB_FRAME_DOTS) hgb_step(&b);
        assert(!a.cpu.locked && !memcmp(&a,&b,sizeof a));
    }
    test_save();
    puts("PASS: 64 polling frames, save replacement, rollback and interrupted save");
}
