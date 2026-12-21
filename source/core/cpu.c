#include "internal.h"
enum { Z=128,N=64,H=32,C=16 };
static inline void idle(Hgb *g){
    if(g->pending_mcycles<g->safe_mcycles) ++g->pending_mcycles;
    else hgb_begin_cycle(g);
}
static uint8_t rd(Hgb *g,uint16_t a){
    idle(g);
    if(a>=0xff00 && a<0xff80) hgb_flush_cpu(g);
    if((a&0xe000)==0xc000 && !g->cgb_mode && !g->dma_active)
        return g->wram[(a>>12)&1][a&4095];
    return hgb_bus_read(g,a,true);
}
static void wr(Hgb *g,uint16_t a,uint8_t v){
    idle(g);
    if(a>=0xff00 && a<0xff80) hgb_flush_cpu(g);
    if((a&0xe000)==0xc000 && !g->cgb_mode && !g->dma_active){
        uint8_t *dst=&g->wram[(a>>12)&1][a&4095];
        if(g->observing_loop && *dst!=v) g->observing_loop=false;
        *dst=v;
        return;
    }
    hgb_bus_write(g,a,v,true);
}
// Opcode and operand fetches dominate busy frames. The low ROM window is
// fixed except under boot overlay, DMA and MBC1 mode 1. Check after clocking
// so the last DMA cycle still exposes the right byte.
static inline bool fixed_rom(const Hgb *g){
    return !g->boot_active && !g->dma_active && g->cart.rom &&
           !(g->cart.mapper==HGB_MBC1 && g->cart.mode);
}
static inline uint8_t fetch(Hgb *g,uint16_t pc){
    idle(g);
    if(pc<0x4000 && fixed_rom(g)) return g->cart.rom[pc];
    if(pc>=0xff00 && pc<0xff80) hgb_flush_cpu(g);
    return hgb_bus_read(g,pc,true);
}
static uint8_t imm(Hgb *g){return fetch(g,g->cpu.pc++);}
static inline uint16_t imm16(Hgb *g){
    unsigned pc=g->cpu.pc;
    if(pc<0x3fff && g->pending_mcycles+2<=g->safe_mcycles && fixed_rom(g)){
        const uint8_t *src=g->cart.rom+pc;
        g->pending_mcycles+=2;
        g->cpu.pc+=2;
        return src[0] | ((uint16_t)src[1]<<8);
    }
    uint8_t l=imm(g);
    return l|((uint16_t)imm(g)<<8);
}
static uint16_t hl(HgbCpu *c){return (c->h<<8)|c->l;}
static uint16_t rp(HgbCpu *c,int p){switch(p){case 0:return (c->b<<8)|c->c;case 1:return(c->d<<8)|c->e;case 2:return hl(c);default:return c->sp;}}
static void setrp(HgbCpu *c,int p,uint16_t v){switch(p){case 0:c->b=v>>8;c->c=v;break;case 1:c->d=v>>8;c->e=v;break;case 2:c->h=v>>8;c->l=v;break;default:c->sp=v;}}
static uint16_t rp2(HgbCpu *c,int p){return p==3?(c->a<<8)|c->f:rp(c,p);}
static void setrp2(HgbCpu *c,int p,uint16_t v){if(p==3){c->a=v>>8;c->f=v&0xf0;}else setrp(c,p,v);}
static uint8_t r(Hgb *g,int i){HgbCpu *c=&g->cpu;switch(i){case 0:return c->b;case 1:return c->c;case 2:return c->d;case 3:return c->e;case 4:return c->h;case 5:return c->l;case 6:return rd(g,hl(c));default:return c->a;}}
static void setr(Hgb *g,int i,uint8_t v){HgbCpu *c=&g->cpu;switch(i){case 0:c->b=v;break;case 1:c->c=v;break;case 2:c->d=v;break;case 3:c->e=v;break;case 4:c->h=v;break;case 5:c->l=v;break;case 6:wr(g,hl(c),v);break;default:c->a=v;}}
static bool cond(HgbCpu *c,int i){switch(i){case 0:return !(c->f&Z);case 1:return c->f&Z;case 2:return !(c->f&C);default:return c->f&C;}}
static void push(Hgb *g,uint16_t v){wr(g,--g->cpu.sp,v>>8);wr(g,--g->cpu.sp,v);}
static uint16_t pop(Hgb *g){uint8_t l=rd(g,g->cpu.sp++);return l|((uint16_t)rd(g,g->cpu.sp++)<<8);}
static void alu(HgbCpu *c,int y,uint8_t v){
 unsigned a=c->a,k=(c->f&C)?1:0,res=0;uint8_t f=0;
 switch(y){
 case 0:case 1:if(y==0)k=0;res=a+v+k;f=((a&15)+(v&15)+k>15?H:0)|(res>255?C:0);break;
 case 2:case 3:case 7:if(y!=3)k=0;res=a-v-k;f=N|((a&15)<((v&15)+k)?H:0)|(a<(unsigned)v+k?C:0);break;
 case 4:res=a&v;f=H;break;case 5:res=a^v;break;case 6:res=a|v;break;
 }
 if(!(res&255))f|=Z;
 c->f=f;if(y!=7)c->a=res;
}
static uint8_t rot(HgbCpu *c,int y,uint8_t v,bool cb){
 unsigned carry=0,old=(c->f&C)?1:0;uint8_t a=v;
 switch(y){case 0:carry=v>>7;a=(v<<1)|carry;break;case 1:carry=v&1;a=(v>>1)|(carry<<7);break;
 case 2:carry=v>>7;a=(v<<1)|old;break;case 3:carry=v&1;a=(v>>1)|(old<<7);break;
 case 4:carry=v>>7;a=v<<1;break;case 5:carry=v&1;a=(v>>1)|(v&128);break;
 case 6:a=(v<<4)|(v>>4);break;case 7:carry=v&1;a=v>>1;break;}
 c->f=(carry?C:0)|(cb&&!a?Z:0);return a;
}
static void cb_op(Hgb *g){unsigned op=imm(g),x=op>>6,y=(op>>3)&7,z=op&7;uint8_t v=r(g,z);
 if(x==0)setr(g,z,rot(&g->cpu,y,v,true));
 else if(x==1)g->cpu.f=(g->cpu.f&C)|H|((v&(1<<y))?0:Z);
 else setr(g,z,x==2?v&~(1<<y):v|(1<<y));}
static void add_sp(HgbCpu *c,uint8_t u,bool to_hl){uint16_t sp=c->sp,v=sp+(int8_t)u;c->f=(((sp&15)+(u&15)>15)?H:0)|(((sp&255)+u>255)?C:0);if(to_hl)setrp(c,2,v);else c->sp=v;}
static void daa(HgbCpu *c){unsigned correction=0;bool carry=c->f&C;if(!(c->f&N)){if((c->f&H)||(c->a&15)>9)correction|=6;if(carry||c->a>0x99){correction|=0x60;carry=true;}c->a+=correction;}else{if(c->f&H)correction|=6;if(carry)correction|=0x60;c->a-=correction;}c->f=(c->f&N)|(carry?C:0)|(c->a?0:Z);}
static void execute(Hgb *g,uint8_t op){
 HgbCpu *c=&g->cpu;
 int x=op>>6,y=(op>>3)&7,z=op&7,p=y>>1,q=y&1;
 uint16_t a,v16;uint8_t v;
 if(x==0){
  switch(z){
  case 0:
   if(y==0)return;
   if(y==1){a=imm16(g);wr(g,a,c->sp);wr(g,a+1,c->sp>>8);return;}
   if(y==2){hgb_flush_cpu(g);c->pc++;if(g->cgb_mode&&(R(g,0xff4d)&1)){bool old=hgb_timer_input(g);g->div=0;hgb_timer_edge(g,old);g->double_speed=!g->double_speed;R(g,0xff4d)=0;}else c->stop=true;return;}
   v=imm(g);if(y==3||cond(c,y-4)){idle(g);c->pc+=(int8_t)v;}return;
  case 1:
   if(!q)setrp(c,p,imm16(g));else{a=hl(c);v16=rp(c,p);unsigned sum=a+v16;c->f=(c->f&Z)|((a&4095)+(v16&4095)>4095?H:0)|(sum>65535?C:0);setrp(c,2,sum);idle(g);}return;
  case 2:
   a=rp(c,p<2?p:2);if(q)c->a=rd(g,a);else wr(g,a,c->a);if(p>=2)setrp(c,2,a+(p==2?1:-1));return;
  case 3:setrp(c,p,rp(c,p)+(q?-1:1));idle(g);return;
  case 4:v=r(g,y);c->f=(c->f&C)|((v&15)==15?H:0)|((uint8_t)(v+1)==0?Z:0);setr(g,y,v+1);return;
  case 5:v=r(g,y);c->f=(c->f&C)|N|((v&15)==0?H:0)|(v==1?Z:0);setr(g,y,v-1);return;
  case 6:v=imm(g);setr(g,y,v);return;
  case 7:switch(y){case 0:case 1:case 2:case 3:c->a=rot(c,y,c->a,false);break;case 4:daa(c);break;case 5:c->a=~c->a;c->f|=N|H;break;case 6:c->f=(c->f&Z)|C;break;case 7:c->f=(c->f&Z)|((c->f&C)?0:C);break;}return;
  }
 }
 if(x==1){if(op==0x76){if(!c->ime&&(g->ie&R(g,0xff0f)&31))c->halt_bug=true;else c->halt=true;}else{v=r(g,z);setr(g,y,v);}return;}
 if(x==2){alu(c,y,r(g,z));return;}
 switch(z){
 case 0:
  if(y<4){idle(g);if(cond(c,y)){c->pc=pop(g);idle(g);}}
  else if(y==4){a=0xff00|imm(g);wr(g,a,c->a);}
  else if(y==5){v=imm(g);idle(g);idle(g);add_sp(c,v,false);}
  else if(y==6){a=0xff00|imm(g);c->a=rd(g,a);}
  else{v=imm(g);idle(g);add_sp(c,v,true);} return;
 case 1:
  if(!q){setrp2(c,p,pop(g));return;}
  switch(p){case 0:c->pc=pop(g);idle(g);break;case 1:c->pc=pop(g);idle(g);c->ime=true;c->ei_delay=0;break;case 2:c->pc=hl(c);break;case 3:c->sp=hl(c);idle(g);break;}return;
 case 2:
  if(y<4){a=imm16(g);if(cond(c,y)){idle(g);c->pc=a;}}
  else if(y==4)wr(g,0xff00|c->c,c->a);
  else if(y==5){a=imm16(g);wr(g,a,c->a);}
  else if(y==6)c->a=rd(g,0xff00|c->c);
  else{a=imm16(g);c->a=rd(g,a);}return;
 case 3:
  if(y==0){a=imm16(g);idle(g);c->pc=a;return;}
  if(y==1){cb_op(g);return;}
  if(y==6){c->ime=false;c->ei_delay=0;return;}
  if(y==7){if(!c->ei_delay)c->ei_delay=2;return;}break;
 case 4:
  if(y<4){a=imm16(g);if(cond(c,y)){idle(g);push(g,c->pc);c->pc=a;}return;}break;
 case 5:
  if(!q){idle(g);push(g,rp2(c,p));return;}
  if(p==0){a=imm16(g);idle(g);push(g,c->pc);c->pc=a;return;}break;
 case 6:alu(c,y,imm(g));return;
 case 7:idle(g);push(g,c->pc);c->pc=y*8;return;
 }
 c->locked=true;snprintf(g->error,sizeof g->error,"Illegal opcode %02X at %04X",op,(uint16_t)(c->pc-1));
}
void hgb_cpu_step(Hgb *g){
 HgbCpu *c=&g->cpu;
 if(g->stall){hgb_flush_cpu(g);unsigned n=g->stall;g->stall=0;hgb_tick(g,n);return;}
 uint8_t pending=g->ie&R(g,0xff0f)&31;
 if(c->locked||c->stop){idle(g);return;}
 if(pending){g->observing_loop=false;c->halt=false;if(c->ime){int i=0;while(!(pending&(1<<i)))i++;c->ime=false;c->ei_delay=0;c->halt_bug=false;R(g,0xff0f)&=~(1<<i);idle(g);idle(g);push(g,c->pc);idle(g);c->pc=0x40+i*8;return;}}
 if(c->halt){idle(g);return;}
 uint8_t op=fetch(g,c->pc);if(c->halt_bug)c->halt_bug=false;else c->pc++;
 if(op==0x76 || op==0x10) g->observing_loop=false;
 execute(g,op);if(c->ei_delay&&!--c->ei_delay)c->ime=true;
 return;
}

unsigned hgb_step(Hgb *g){
    uint64_t before=g->tcycles;
    hgb_cpu_step(g);
    hgb_flush_cpu(g);
    hgb_sync_audio(g);
    return (unsigned)(g->tcycles-before);
}

// LDH A,[LY] / CP register or immediate / JR Z or NZ back to LDH.
// Only collapse complete taken iterations from immutable ROM. The normal
// interpreter handles any iteration touching an event or the frame boundary.
void hgb_repeat_ly(Hgb *g,unsigned remaining,unsigned length){
    HgbCpu *c=&g->cpu;
    unsigned pc=c->pc;
    if(pc+length>0x8000 || g->boot_active || g->dma_active || g->stall ||
       c->halt || c->halt_bug || c->stop || c->locked || c->ei_delay ||
       (g->ie & R(g,0xff0f) & 31) || g->ppu.ly==153) return;
    if(hgb_cart_read(g,pc)!=0xf0 || hgb_cart_read(g,pc+1)!=0x44) return;
    unsigned cmp=hgb_cart_read(g,pc+2);
    unsigned jump=hgb_cart_read(g,pc+length-2);
    if((jump!=0x20 && jump!=0x28) ||
       hgb_cart_read(g,pc+length-1)!=256-length) return;
    uint8_t v;
    if(length==5 && cmp>=0xb8 && cmp<=0xbd) v=r(g,cmp&7);
    else if(length==6 && cmp==0xfe) v=hgb_cart_read(g,pc+3);
    else return;
    uint8_t ly=g->ppu.ly;
    if((ly==v)!=(jump==0x28)) return;
    if(hgb_poll_span(g,remaining,length==5?28:32)){
        g->observing_loop=false;
        c->a=ly;
        alu(c,7,v);
    }
}
