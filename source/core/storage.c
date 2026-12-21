#include "internal.h"
#include <errno.h>
#include <sys/stat.h>

// Some filesystems reject rename over an existing file. Keep the old
// file available until the replacement is installed. Never reuse an
// unresolved backup left by an interrupted replacement.
static bool backup_clear(const char *path,char prev[1024]){
    if(snprintf(prev,1024,"%s.hgb-prev",path)>=1024){errno=ENAMETOOLONG;return false;}
    struct stat st;
    if(!stat(prev,&st)){errno=EEXIST;return false;}
    return errno==ENOENT;
}

static bool atomic_write(const char *path,const void *p,size_t n){
    char tmp[1024],prev[1024];
    if(!backup_clear(path,prev)) return false;
    snprintf(tmp,sizeof tmp,"%s.tmp",path);
    FILE *f=fopen(tmp,"wb");
    if(!f) return false;
    bool ok=fwrite(p,1,n,f)==n;
    if(fclose(f)) ok=false;
    if(ok && !rename(tmp,path)) return true;
    int err=errno;
    if(ok){
        struct stat st;
        if(!stat(path,&st) && S_ISREG(st.st_mode) && !rename(path,prev)){
            if(!rename(tmp,path)){
                if(remove(prev)) return false;
                return true;
            }
            err=errno;
            if(rename(prev,path)) return false; // preserve both files for recovery
        }
    }
    remove(tmp);
    errno=err;
    return false;
}
static void suffix(char *out,size_t n,const char *p,const char *s){snprintf(out,n,"%s%s",p,s);}
bool hgb_save(Hgb *g,const char *path){
 HgbCart *c=&g->cart;
 if(!c->battery)return true;
 if(c->ram_size&&!atomic_write(path,c->ram,c->ram_size))return false;
 if(c->rtc){uint8_t d[17]={'H','R','T','1'};memcpy(d+4,c->rtc_reg,5);uint64_t t=(uint64_t)time(NULL);for(int i=0;i<8;i++)d[9+i]=t>>(i*8);char p[1024];suffix(p,sizeof p,path,".rtc");if(!atomic_write(p,d,sizeof d))return false;}
 c->dirty=false;return true;
}
bool hgb_load_save(Hgb *g,const char *path){
 HgbCart *c=&g->cart;if(!c->battery)return true;
 char prev[1024];
 if(!backup_clear(path,prev))return false;
 if(c->rtc){
  char rtc[1024];suffix(rtc,sizeof rtc,path,".rtc");
  if(!backup_clear(rtc,prev))return false;
 }
 if(c->ram_size){
  FILE *f=fopen(path,"rb");
  if(f){uint8_t *buf=malloc(c->ram_size);if(!buf){fclose(f);return false;}size_t n=fread(buf,1,c->ram_size,f);bool exact=fgetc(f)==EOF&&!ferror(f);fclose(f);if(n!=c->ram_size||!exact){free(buf);return false;}memcpy(c->ram,buf,n);free(buf);}
  else if(errno!=ENOENT)return false;
 }
 if(c->rtc){char p[1024];suffix(p,sizeof p,path,".rtc");FILE *f=fopen(p,"rb");if(f){uint8_t d[17];size_t n=fread(d,1,sizeof d,f);fclose(f);if(n!=sizeof d||memcmp(d,"HRT1",4))return false;memcpy(c->rtc_reg,d+4,5);c->rtc_epoch=0;for(int i=0;i<8;i++)c->rtc_epoch|=(uint64_t)d[9+i]<<(i*8);hgb_rtc_sync(c);}}
 return true;
}
// Development-format snapshots: versioned, ROM-bound, native ABI only.
// Never restore pointers or callbacks from disk.
typedef struct {char magic[8];uint32_t abi,crc,rom_crc,ram_size,boot_crc;} StateHeader;
bool hgb_save_state(Hgb *g,const char *path){
 if(!g->cart.rom)return false;
 size_t n=sizeof(StateHeader)+sizeof(Hgb)+g->cart.ram_size;
 uint8_t *buf=calloc(1,n);Hgb *copy=malloc(sizeof *copy);
 if(!buf||!copy){free(buf);free(copy);return false;}
 *copy=*g;copy->cart.rom=NULL;copy->cart.ram=NULL;copy->serial_out=NULL;copy->serial_user=NULL;
 StateHeader h={{'H','G','B','S','0','0','0','1'},sizeof(Hgb),0,g->cart.crc,g->cart.ram_size,hgb_crc32(g->boot,g->boot_size)};
 memcpy(buf+sizeof h,copy,sizeof *copy);if(g->cart.ram_size)memcpy(buf+sizeof h+sizeof *copy,g->cart.ram,g->cart.ram_size);
 h.crc=hgb_crc32(buf+sizeof h,n-sizeof h);memcpy(buf,&h,sizeof h);
 bool ok=atomic_write(path,buf,n);free(copy);free(buf);return ok;
}
bool hgb_load_state(Hgb *g,const char *path){
 if(!g->cart.rom)return false;
 FILE *f=fopen(path,"rb");if(!f)return false;
 StateHeader h;bool ok=fread(&h,1,sizeof h,f)==sizeof h;
 if(!ok||memcmp(h.magic,"HGBS0001",8)||h.abi!=sizeof(Hgb)||h.rom_crc!=g->cart.crc||h.ram_size!=g->cart.ram_size||h.boot_crc!=hgb_crc32(g->boot,g->boot_size)){fclose(f);return false;}
 size_t n=sizeof(Hgb)+g->cart.ram_size;uint8_t *buf=malloc(n);if(!buf){fclose(f);return false;}
 ok=fread(buf,1,n,f)==n&&fgetc(f)==EOF&&hgb_crc32(buf,n)==h.crc;fclose(f);
 // Snapshots are trusted local development files, not a public interchange format.
 if(ok){Hgb *s=(Hgb*)buf;if(s->cart.rom_size!=g->cart.rom_size||s->cart.ram_size!=g->cart.ram_size||s->cart.mapper!=g->cart.mapper||s->boot_size!=g->boot_size||s->model!=g->model||s->ppu.ly>=154||s->ppu.dot>=456||s->ppu.mode>3||s->dma_index>160||s->apu.rd>=HGB_AUDIO_CAP||s->apu.wr>=HGB_AUDIO_CAP||s->hdma_blocks>128){ok=false;}else{
  s->cart.rom=g->cart.rom;s->cart.ram=g->cart.ram;s->serial_out=g->serial_out;s->serial_user=g->serial_user;
  if(g->cart.ram_size)memcpy(g->cart.ram,buf+sizeof(Hgb),g->cart.ram_size);
  s->pending_mcycles=s->safe_mcycles=0;s->observing_loop=false;
  *g=*s;g->apu.rd=g->apu.wr;g->cart.dirty=true;
 }}
 free(buf);return ok;
}
