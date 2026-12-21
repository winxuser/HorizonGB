#include "internal.h"
static unsigned freq(Hgb *g,int i){unsigned a=i==0?0xff13:i==1?0xff18:0xff1d;return R(g,a)|((R(g,a+1)&7)<<8);}
static unsigned period(Hgb *g,int i){
 if(i<3)return (2048-freq(g,i))*(i==2?2:4);
 static const unsigned d[]={8,16,32,48,64,80,96,112};return d[R(g,0xff22)&7]<<(R(g,0xff22)>>4);
}
static unsigned envaddr(int i){return i==0?0xff12:i==1?0xff17:0xff21;}
static unsigned ctrladdr(int i){static const unsigned a[]={0xff14,0xff19,0xff1e,0xff23};return a[i];}
static bool dac(Hgb *g,int i){return i==2?(R(g,0xff1a)&128)!=0:(R(g,envaddr(i))&0xf8)!=0;}
static int sweep_calc(Hgb *g){HgbChannel *c=&g->apu.ch[0];int shift=R(g,0xff10)&7;int delta=c->sweep_shadow>>shift;if(R(g,0xff10)&8){c->sweep_neg_used=true;return c->sweep_shadow-delta;}return c->sweep_shadow+delta;}
static void trigger(Hgb *g,int i){
 HgbChannel *c=&g->apu.ch[i];c->on=dac(g,i);if(!c->length)c->length=i==2?256:64;c->counter=period(g,i);c->phase=0;c->lfsr=0x7fff;
 if(i!=2){unsigned e=R(g,envaddr(i));c->volume=e>>4;c->env_timer=(e&7)?e&7:8;}
 if(i==0){unsigned s=R(g,0xff10);c->sweep_shadow=freq(g,0);c->sweep_timer=((s>>4)&7)?(s>>4)&7:8;c->sweep_enabled=(s&0x77)!=0;c->sweep_neg_used=false;if((s&7)&&sweep_calc(g)>2047)c->on=false;}
}
uint8_t hgb_apu_read(Hgb *g,uint16_t a){
 static const uint8_t mask[]={0x80,0x3f,0,0xff,0xbf,0xff,0x3f,0,0xff,0xbf,0x7f,0xff,0x9f,0xff,0xbf,0xff,0xff,0,0,0xbf,0,0,0x70};
 if(a==0xff26){uint8_t v=(R(g,a)&128)|0x70;for(int i=0;i<4;i++)if(g->apu.ch[i].on)v|=1<<i;return v;}
 if(a>=0xff30)return R(g,a);
 if(a>0xff26)return 0xff;
 return R(g,a)|mask[a-0xff10];
}
void hgb_apu_write(Hgb *g,uint16_t a,uint8_t v){
 if(a>=0xff30){R(g,a)=v;return;}
 if(a==0xff26){if(!(v&128)){memset(g->io+0x10,0,0x17);memset(g->apu.ch,0,sizeof g->apu.ch);g->apu.step=0;}R(g,a)=v&128;return;}
 if(!(R(g,0xff26)&128)||a>0xff25)return;
 if(a==0xff10&&g->apu.ch[0].sweep_neg_used&&!(v&8))g->apu.ch[0].on=false;
 R(g,a)=v;
 switch(a){
 case 0xff11:g->apu.ch[0].length=64-(v&63);break;
 case 0xff16:g->apu.ch[1].length=64-(v&63);break;
 case 0xff1b:g->apu.ch[2].length=256-v;break;
 case 0xff20:g->apu.ch[3].length=64-(v&63);break;
 case 0xff12:if(!dac(g,0))g->apu.ch[0].on=false;break;
 case 0xff17:if(!dac(g,1))g->apu.ch[1].on=false;break;
 case 0xff1a:if(!dac(g,2))g->apu.ch[2].on=false;break;
 case 0xff21:if(!dac(g,3))g->apu.ch[3].on=false;break;
 case 0xff14:case 0xff19:case 0xff1e:case 0xff23:if(v&128)trigger(g,a==0xff14?0:a==0xff19?1:a==0xff1e?2:3);break;
 }
}
void hgb_apu_seq(Hgb *g){
 if(!(R(g,0xff26)&128))return;
 unsigned s=g->apu.step;
 if(!(s&1))for(int i=0;i<4;i++){HgbChannel *c=&g->apu.ch[i];if((R(g,ctrladdr(i))&64)&&c->length&&!--c->length)c->on=false;}
 if(s==2||s==6){HgbChannel *c=&g->apu.ch[0];if(c->sweep_timer&&!--c->sweep_timer){unsigned v=R(g,0xff10),p=(v>>4)&7;c->sweep_timer=p?p:8;if(c->sweep_enabled&&p){int n=sweep_calc(g);if(n>2047)c->on=false;else if(v&7){c->sweep_shadow=n;R(g,0xff13)=n;R(g,0xff14)=(R(g,0xff14)&0xf8)|(n>>8);if(sweep_calc(g)>2047)c->on=false;}}}}
 if(s==7)for(int i=0;i<4;i++){if(i==2)continue;HgbChannel *c=&g->apu.ch[i];unsigned v=R(g,envaddr(i)),p=v&7;if(p&&c->env_timer&&!--c->env_timer){c->env_timer=p;if(v&8){if(c->volume<15)c->volume++;}else if(c->volume)c->volume--;}}
 g->apu.step=(s+1)&7;
}
static void apu_mix_sample(Hgb *g)
{
    HgbApu *a = &g->apu;
int l=0,r=0;
 static const uint8_t duties[]={0x01,0x81,0x87,0x7e};
 if(R(g,0xff26)&128)for(int i=0;i<4;i++){
  HgbChannel *c=&a->ch[i];if(!c->on)continue;int v=0;
  if(i<2){unsigned d=R(g,i==0?0xff11:0xff16)>>6;v=(duties[d]&(1<<c->phase))?c->volume:0;}
  else if(i==2){unsigned b=R(g,0xff30+(c->phase>>1)),shift=(R(g,0xff1c)>>5)&3;v=shift?((c->phase&1?b&15:b>>4)>>(shift-1)):0;}
  else v=(c->lfsr&1)?0:c->volume;
  int sample=v*2-15;if(R(g,0xff25)&(1<<(i+4)))l+=sample;if(R(g,0xff25)&(1<<i))r+=sample;
 }
 l*=((R(g,0xff24)>>4)&7)+1;r*=(R(g,0xff24)&7)+1;
 unsigned next=(a->wr+1)%HGB_AUDIO_CAP;if(next==a->rd)a->rd=(a->rd+1)%HGB_AUDIO_CAP;
 a->audio[a->wr*2]=l*60;a->audio[a->wr*2+1]=r*60;a->wr=next;
}


void hgb_apu_advance(Hgb *g, unsigned dots)
{
    HgbApu *a = &g->apu;
    bool powered = (R(g, 0xff26) & 128) != 0;

    while (dots) {
        unsigned chunk = 128 - a->sample_counter;

        if (chunk > dots)
            chunk = dots;

        if (powered) {
            for (int i = 0; i < 4; i++) {
                HgbChannel *c = &a->ch[i];

                if (!c->on || !c->counter)
                    continue;

                unsigned remaining = chunk;

                while (remaining >= c->counter) {
                    remaining -= c->counter;
                    c->counter = period(g, i);

                    if (i < 2) {
                        c->phase = (c->phase + 1) & 7;
                    }
                    else if (i == 2) {
                        c->phase = (c->phase + 1) & 31;
                    }
                    else {
                        unsigned b =
                            (c->lfsr ^ (c->lfsr >> 1)) & 1;

                        c->lfsr =
                            (c->lfsr >> 1) | (b << 14);

                        if (R(g, 0xff22) & 8)
                            c->lfsr =
                                (c->lfsr & ~64) | (b << 6);
                    }
                }

                c->counter -= remaining;
            }
        }

        a->sample_counter += chunk;
        dots -= chunk;

        if (a->sample_counter == 128) {
            a->sample_counter = 0;
            apu_mix_sample(g);
        }
    }
}

void hgb_apu_tick(Hgb *g)
{
    hgb_apu_advance(g, 1);
}

unsigned hgb_audio_read(Hgb *g,int16_t *out,unsigned frames){unsigned n=0;while(n<frames&&g->apu.rd!=g->apu.wr){out[n*2]=g->apu.audio[g->apu.rd*2];out[n*2+1]=g->apu.audio[g->apu.rd*2+1];g->apu.rd=(g->apu.rd+1)%HGB_AUDIO_CAP;n++;}return n;}
