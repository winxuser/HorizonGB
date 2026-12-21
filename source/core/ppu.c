#include "internal.h"
static uint16_t dmg_color(unsigned pal,unsigned n){
 static const uint16_t colors[]={0x7fff,0x56b5,0x294a,0};
 return colors[(pal>>(n*2))&3];
}
static uint16_t color(const uint8_t *pal,unsigned i,unsigned n){unsigned p=(i*4+n)*2;return (pal[p]|pal[p+1]<<8)&0x7fff;}
void hgb_draw_line(Hgb *g){
 HgbPpu *p=&g->ppu;unsigned y=p->ly,lcdc=R(g,0xff40);if(y>=144)return;
 bool cgb=g->cgb_mode,compat=g->model==HGB_CGB&&!cgb;
 uint8_t bg[160],priority[160];
 // Decode each tile row once, splitting partial tiles at the window edge.
 unsigned wx = R(g,0xff4b);
 bool enabled = cgb || (lcdc&1);
 unsigned split = (enabled && (lcdc&32) && y>=R(g,0xff4a) && wx<=166)
                  ? (wx<7 ? 0 : wx-7) : 160;
 uint16_t *out = p->pixels + y*160;
 uint16_t mono[4];
 if(!cgb){
  for(unsigned i=0;i<4;i++)
   mono[i]=compat ? color(g->bgpal,0,(R(g,0xff47)>>(2*i))&3)
                  : dmg_color(R(g,0xff47),i);
 }
 for(unsigned x=0;x<160;){
  bool win = x>=split;
  unsigned end = win ? 160 : split;
  unsigned sx = win ? x+7-wx : (x+R(g,0xff43))&255;
  unsigned sy = win ? p->window_line : (y+R(g,0xff42))&255;
  unsigned map = (lcdc & (win ? 64 : 8)) ? 0x1c00 : 0x1800;
  unsigned m = map+(sy/8)*32+sx/8;
  unsigned tile=g->vram[0][m],attr=cgb?g->vram[1][m]:0;
  unsigned addr=(lcdc&16)?tile*16:(unsigned)(0x1000+(int8_t)tile*16);
  addr += 2*((sy&7)^((attr&64)?7:0));
  const uint8_t *row = g->vram[(attr>>3)&1]+addr;
  unsigned lo=enabled?row[0]:0,hi=enabled?row[1]:0;
  // A complete monochrome tile needs no flip or priority attributes.
  // Flat rows are frequent in text boxes and blank areas. Keep raw indices
  // as well as shades so sprites behind the background still compose correctly.
  if(!cgb && !(sx&7) && end-x>=8){
   if((lo==0 || lo==255) && (hi==0 || hi==255)){
    unsigned n=(lo&1)|((hi&1)<<1);
    memset(bg+x,n,8);
    for(unsigned j=0;j<8;j++) out[x+j]=mono[n];
   }else{
    for(unsigned j=0;j<8;j++){
     unsigned bit=7-j;
     unsigned n=((lo>>bit)&1)|(((hi>>bit)&1)<<1);
     bg[x+j]=n;
     out[x+j]=mono[n];
    }
   }
   x+=8;
   continue;
  }
  unsigned flip=(attr&32)?0:7;
  for(unsigned col=sx&7;col<8 && x<end;col++,x++){
   unsigned bit=col^flip;
   unsigned n=((lo>>bit)&1)|(((hi>>bit)&1)<<1);
   bg[x]=n;
   priority[x]=attr>>7;
   out[x]=cgb ? color(g->bgpal,attr&7,n) : mono[n];
  }
 }
 if(split<160) p->window_line++;
 if(!(lcdc&2))return;
 int sprites[10],num=0,height=(lcdc&4)?16:8;
 for(int i=0;i<40&&num<10;i++){int sy=g->oam[i*4]-16;if((int)y>=sy&&(int)y<sy+height)sprites[num++]=i;}
 // Resolve sprite overlap independently of background priority.
 bool x_priority=!cgb||(R(g,0xff6c)&1);
 for(int i=1;i<num;i++){int s=sprites[i],j=i;while(j>0&&x_priority&&g->oam[sprites[j-1]*4+1]>g->oam[s*4+1]){sprites[j]=sprites[j-1];j--;}sprites[j]=s;}
 if(!num) return;
 // First opaque sprite owns the pixel even when hidden by the background.
 bool taken[160]={false};
 for(int j=0;j<num;j++){
  int s=sprites[j]*4,sx=g->oam[s+1]-8,sy=g->oam[s]-16;
  if(sx<=-8 || sx>=160) continue;
  unsigned tile=g->oam[s+2],attr=g->oam[s+3],r=y-sy;
  if(attr&64) r=height-1-r;
  if(height==16) tile&=254;
  const uint8_t *row=g->vram[cgb?(attr>>3)&1:0]+tile*16+r*2;
  unsigned pal=(attr&16)?R(g,0xff49):R(g,0xff48);
  for(int x=sx<0?0:sx;x<sx+8 && x<160;x++){
   if(taken[x]) continue;
   unsigned bit=(x-sx)^((attr&32)?0:7);
   unsigned n=((row[0]>>bit)&1)|(((row[1]>>bit)&1)<<1);
   if(!n) continue;
   taken[x]=true;
   if(bg[x] && (cgb ? ((lcdc&1)&&(priority[x]||(attr&128))) : (attr&128))) continue;
   out[x]=cgb?color(g->objpal,attr&7,n):compat?color(g->objpal,(attr>>4)&1,(pal>>(n*2))&3):dmg_color(pal,n);
  }
 }
}
void hgb_stat(Hgb *g){
 HgbPpu *p=&g->ppu;unsigned stat=R(g,0xff41);bool lyc=p->ly==R(g,0xff45);
 bool line=(R(g,0xff40)&128)&&(((stat&64)&&lyc)||((stat&32)&&p->mode==2)||((stat&16)&&p->mode==1)||((stat&8)&&p->mode==0));
 if(line&&!p->stat_line)IRQ(g,1);
 p->stat_line=line;
}
void hgb_ppu_tick(Hgb *g){
 HgbPpu *p=&g->ppu;if(!(R(g,0xff40)&128))return;
 p->dot++;
 if(p->ly<144){
  if(p->dot==80){p->mode=3;hgb_stat(g);}
  if(p->dot==252){hgb_draw_line(g);p->mode=0;hgb_stat(g);if(g->hdma_active)hgb_hdma_block(g);}
 }
 if(p->dot>=456){
  p->dot=0;p->ly++;
  if(p->ly==144){p->mode=1;p->frames++;IRQ(g,0);}
  else if(p->ly>=154){p->ly=0;p->window_line=0;p->mode=2;}
  else if(p->ly<144)p->mode=2;
  hgb_stat(g);
 }
}
