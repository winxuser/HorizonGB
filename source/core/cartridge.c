#include "internal.h"
uint32_t hgb_crc32(const void *data,size_t n) {
 const uint8_t *p=data; uint32_t c=~0u;
 while(n--){c^=*p++;for(int i=0;i<8;i++)c=(c>>1)^(0xedb88320u & (0u-(c&1)));}
 return ~c;
}
bool hgb_cart_load(Hgb *g,const uint8_t *p,size_t n) {
 if(n<0x150 || n>8u*1024*1024 || n%16384){snprintf(g->error,sizeof g->error,"Invalid ROM size: %zu",n);return false;}
 HgbCart c={0}; uint8_t t=p[0x147],rs=p[0x149];
 switch(t){
 case 0:case 8:case 9:c.mapper=HGB_ROM;c.battery=t==9;break;
 case 1:case 2:case 3:c.mapper=HGB_MBC1;c.battery=t==3;break;
 case 5:case 6:c.mapper=HGB_MBC2;c.battery=t==6;break;
 case 0x0f:case 0x10:case 0x11:case 0x12:case 0x13:c.mapper=HGB_MBC3;c.battery=t==0x0f||t==0x10||t==0x13;c.rtc=t==0x0f||t==0x10;break;
 case 0x19:case 0x1a:case 0x1b:case 0x1c:case 0x1d:case 0x1e:c.mapper=HGB_MBC5;c.battery=t==0x1b||t==0x1e;c.rumble=t>=0x1c;break;
 default:snprintf(g->error,sizeof g->error,"Unsupported cartridge type $%02X",t);return false;}
 static const size_t ram_sizes[]={0,2048,8192,32768,131072,65536};
 c.ram_size=c.mapper==HGB_MBC2?512:(rs<6?ram_sizes[rs]:0);
 if(t==0||t==1||t==0x0f||t==0x11||t==0x19||t==0x1c)c.ram_size=0;
 c.rom=malloc(n); if(c.ram_size)c.ram=calloc(c.ram_size,1);
 if(!c.rom||(c.ram_size&&!c.ram)){free(c.rom);free(c.ram);snprintf(g->error,sizeof g->error,"Out of memory");return false;}
 memcpy(c.rom,p,n);c.rom_size=n;c.bank=1;c.crc=hgb_crc32(p,n);
 size_t title_len=(p[0x143]&0x80)?11:16;
 for(size_t i=0;i<title_len&&p[0x134+i];i++){uint8_t ch=p[0x134+i];c.title[i]=(ch>=32&&ch<=126)?ch:'?';}
 free(g->cart.rom);free(g->cart.ram);g->cart=c;
 return true;
}
static size_t rom_offset(HgbCart *c,unsigned bank,uint16_t a){
 unsigned banks=(unsigned)(c->rom_size/16384);
 // HGB_SPEED1: preserve wrapping for unusual ROM sizes.
 if(bank >= banks){
     if(!banks) return 0;
     if((banks & (banks-1)) == 0) bank &= banks-1;
     else bank %= banks;
 }
 return (size_t)bank*16384+(a&0x3fff);
}
static size_t ram_offset(HgbCart *c,uint16_t a){
 unsigned bank=c->mapper==HGB_MBC1?(c->mode?c->high:0):c->ram_bank;
 return ((size_t)bank*8192+(a-0xa000))%c->ram_size;
}
uint8_t hgb_cart_read(Hgb *g,uint16_t a){
 HgbCart *c=&g->cart;
 if(a<0x8000){
  if(!c->rom)return 0xff;
  unsigned bank=0;
  if(a>=0x4000){bank=c->mapper==HGB_ROM?1:c->bank;if(c->mapper==HGB_MBC1)bank|=(unsigned)c->high<<5;}
  else if(c->mapper==HGB_MBC1&&c->mode)bank=(unsigned)c->high<<5;
  return c->rom[rom_offset(c,bank,a)];
 }
 if(!c->ram_enable&&c->mapper!=HGB_ROM)return 0xff;
 if(c->mapper==HGB_MBC3&&c->ram_bank>=8&&c->ram_bank<=12)return c->rtc?(c->latched?c->rtc_latched:c->rtc_reg)[c->ram_bank-8]:0xff;
 if(c->mapper==HGB_MBC3&&c->ram_bank>3)return 0xff;
 if(!c->ram_size)return 0xff;
 if(c->mapper==HGB_MBC2)return 0xf0|(c->ram[a&511]&15);
 return c->ram[ram_offset(c,a)];
}
void hgb_cart_write(Hgb *g,uint16_t a,uint8_t v){
 HgbCart *c=&g->cart;
 if(a<0x8000){
  switch(c->mapper){
  case HGB_ROM:break;
  case HGB_MBC1:
   if(a<0x2000)c->ram_enable=(v&15)==10;
   else if(a<0x4000){c->bank=v&31;if(!c->bank)c->bank=1;}
   else if(a<0x6000)c->high=v&3;else c->mode=v&1;
   break;
  case HGB_MBC2:if(a<0x4000){if(a&0x100){c->bank=v&15;if(!c->bank)c->bank=1;}else c->ram_enable=(v&15)==10;}break;
  case HGB_MBC3:
   if(a<0x2000)c->ram_enable=(v&15)==10;
   else if(a<0x4000){c->bank=v&127;if(!c->bank)c->bank=1;}
   else if(a<0x6000)c->ram_bank=v;
   else {if(c->latch_prev==0&&v==1&&c->rtc){memcpy(c->rtc_latched,c->rtc_reg,5);c->latched=true;}c->latch_prev=v;}break;
  case HGB_MBC5:
   if(a<0x2000)c->ram_enable=(v&15)==10;
   else if(a<0x3000)c->bank=(c->bank&0x100)|v;
   else if(a<0x4000)c->bank=(c->bank&255)|((v&1)<<8);
   else if(a<0x6000)c->ram_bank=v&(c->rumble?7:15);
   break;
  }return;
 }
 if(!c->ram_enable&&c->mapper!=HGB_ROM)return;
 if(c->mapper==HGB_MBC3&&c->ram_bank>=8&&c->ram_bank<=12){
  if(c->rtc){unsigned i=c->ram_bank-8;static const uint8_t masks[]={63,63,31,255,193};c->rtc_reg[i]=v&masks[i];c->dirty=true;}return;
 }
 if(c->mapper==HGB_MBC3&&c->ram_bank>3)return;
 if(c->ram_size){size_t offset=c->mapper==HGB_MBC2?(a&511):ram_offset(c,a);c->ram[offset]=c->mapper==HGB_MBC2?v&15:v;c->dirty=true;}
}
static void rtc_add(HgbCart *c,uint64_t delta){
 uint8_t *r=c->rtc_reg;if(!c->rtc||(r[4]&64))return;
 unsigned day=r[3]|((r[4]&1)<<8);
 uint64_t sec=(((uint64_t)day*24+r[2])*60+r[1])*60+r[0]+delta;
 uint64_t days=sec/86400;sec%=86400;
 if(days>=512)r[4]|=128;
 day=(unsigned)(days&511);r[4]=(r[4]&0xc0)|(day>>8);r[3]=day&255;
 r[2]=sec/3600;r[1]=(sec/60)%60;r[0]=sec%60;c->dirty=true;
}
void hgb_rtc_second(HgbCart *c){rtc_add(c,1);}
void hgb_rtc_sync(HgbCart *c){uint64_t now=(uint64_t)time(NULL);if(c->rtc_epoch&&now>c->rtc_epoch)rtc_add(c,now-c->rtc_epoch);c->rtc_epoch=now;}
