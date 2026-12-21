#include "hgb_frontend.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
bool hgb_join(char *out,size_t n,const char *dir,const char *name){size_t len=strlen(dir);int k=snprintf(out,n,"%s%s%s",dir,len&&dir[len-1]=='/'?"":"/",name);return k>=0&&(size_t)k<n;}
static void setstr(char *p,size_t n,const char *v){if(!n)return;size_t len=strlen(v);if(len>=n)len=n-1;memcpy(p,v,len);p[len]=0;}
static bool dir_ok(const char *p){struct stat s;return stat(p,&s)==0&&S_ISDIR(s.st_mode);}
static bool mkdirs(const char *path){
 char p[HGB_PATH];setstr(p,sizeof p,path);size_t n=strlen(p);
 if(n>1&&p[n-1]=='/')p[n-1]=0;
 for(char *s=p+1;*s;s++)if(*s=='/'&&s[-1]!=':'){*s=0;if(mkdir(p,0777)&&errno!=EEXIST)return false;*s='/';}
 return !mkdir(p,0777)||errno==EEXIST;
}
void hgb_config_default(HgbConfig *c,const char *root){
 memset(c,0,sizeof *c);setstr(c->root,sizeof c->root,root);
 hgb_join(c->dmg,sizeof c->dmg,root,"bios/dmg_boot.bin");hgb_join(c->cgb,sizeof c->cgb,root,"bios/cgb_boot.bin");
 hgb_join(c->saves,sizeof c->saves,root,"saves");hgb_join(c->states,sizeof c->states,root,"states");hgb_join(c->shots,sizeof c->shots,root,"screenshots");hgb_join(c->covers,sizeof c->covers,root,"covers");
 hgb_join(c->romdirs[0],HGB_PATH,root,"roms");c->ndirs=1;c->recursive=1;c->scale=1;c->volume=100;c->fast=2;
}
bool hgb_add_dir(HgbConfig *c,const char *path){
 if(strlen(path)>=HGB_PATH||!dir_ok(path)||strchr(path,'\n')||strchr(path,'\r'))return false;
 for(unsigned i=0;i<c->ndirs;i++)if(!strcmp(c->romdirs[i],path))return true;
 if(c->ndirs==HGB_MAX_DIRS)return false;
 setstr(c->romdirs[c->ndirs++],HGB_PATH,path);return true;
}
bool hgb_make_dirs(const HgbConfig *c){char p[HGB_PATH];hgb_join(p,sizeof p,c->root,"bios");bool ok=mkdirs(p);hgb_join(p,sizeof p,c->root,"roms");return mkdirs(p)&&mkdirs(c->saves)&&mkdirs(c->states)&&mkdirs(c->shots)&&mkdirs(c->covers)&&ok;}
bool hgb_config_load(HgbConfig *c){
 char p[HGB_PATH];hgb_join(p,sizeof p,c->root,"config.ini");FILE *f=fopen(p,"r");if(!f)return false;
 char line[HGB_PATH+40];c->ndirs=0;
 while(fgets(line,sizeof line,f)){
  line[strcspn(line,"\r\n")]=0;char *v=strchr(line,'=');if(!v)continue;*v++=0;unsigned n=(unsigned)strtoul(v,NULL,10);
  if(strlen(v)>=HGB_PATH)continue;
  if(!strcmp(line,"romdir")){if(c->ndirs<HGB_MAX_DIRS)setstr(c->romdirs[c->ndirs++],HGB_PATH,v);}
  else if(!strcmp(line,"dmg"))setstr(c->dmg,HGB_PATH,v);
  else if(!strcmp(line,"cgb"))setstr(c->cgb,HGB_PATH,v);
  else if(!strcmp(line,"saves"))setstr(c->saves,HGB_PATH,v);
  else if(!strcmp(line,"states"))setstr(c->states,HGB_PATH,v);
  else if(!strcmp(line,"shots"))setstr(c->shots,HGB_PATH,v);
  else if(!strcmp(line,"covers"))setstr(c->covers,HGB_PATH,v);
  else if(!strcmp(line,"scale"))c->scale=n%4;
  else if(!strcmp(line,"palette"))c->palette=n%3;
  else if(!strcmp(line,"correction"))c->correction=n%2;
  else if(!strcmp(line,"boot"))c->boot=n%3;
  else if(!strcmp(line,"model"))c->model=n%3;
  else if(!strcmp(line,"recursive"))c->recursive=n!=0;
  else if(!strcmp(line,"alongside"))c->alongside=n!=0;
  else if(!strcmp(line,"volume"))c->volume=n<=100?n:100;
  else if(!strcmp(line,"fast"))c->fast=n==4?4:2;
 }
 fclose(f);return true;
}
bool hgb_config_save(const HgbConfig *c){
 char p[HGB_PATH],tmp[HGB_PATH];hgb_join(p,sizeof p,c->root,"config.ini");hgb_join(tmp,sizeof tmp,c->root,"config.tmp");
 FILE *f=fopen(tmp,"w");if(!f)return false;
 fprintf(f,"# HorizonGB configuration\n");
 for(unsigned i=0;i<c->ndirs;i++)fprintf(f,"romdir=%s\n",c->romdirs[i]);
 fprintf(f,"dmg=%s\ncgb=%s\nsaves=%s\nstates=%s\nshots=%s\ncovers=%s\nscale=%u\npalette=%u\ncorrection=%u\nboot=%u\nmodel=%u\nrecursive=%u\nalongside=%u\nvolume=%u\nfast=%u\n",c->dmg,c->cgb,c->saves,c->states,c->shots,c->covers,c->scale,c->palette,c->correction,c->boot,c->model,c->recursive,c->alongside,c->volume,c->fast);
 bool ok=!ferror(f);if(fclose(f))ok=false;if(ok)ok=!rename(tmp,p);if(!ok)remove(tmp);return ok;
}
static bool is_rom(const char *n){const char *e=strrchr(n,'.');return e&&(!strcasecmp(e,".gb")||!strcasecmp(e,".gbc")||!strcasecmp(e,".dmg")||!strcasecmp(e,".cgb"));}
bool hgb_game_info(HgbGame *g,const char *p){
 if(!is_rom(p)||strlen(p)>=HGB_PATH)return false;
 FILE *f=fopen(p,"rb");if(!f)return false;uint8_t h[0x150];bool ok=fread(h,1,sizeof h,f)==sizeof h;fclose(f);if(!ok)return false;
 memset(g,0,sizeof *g);setstr(g->path,sizeof g->path,p);const char *s=strrchr(p,'/');setstr(g->name,sizeof g->name,s?s+1:p);char *ext=strrchr(g->name,'.');if(ext)*ext=0;
 g->color=h[0x143]&128;g->only_color=(h[0x143]&0xc0)==0xc0;unsigned n=g->color?11:16;
 for(unsigned i=0;i<n&&h[0x134+i];i++){uint8_t ch=h[0x134+i];g->title[i]=ch>=32&&ch<=126?ch:'?';}
 return true;
}
static int cmp_entry(const void *a,const void *b){const HgbEntry *x=a,*y=b;if(x->directory!=y->directory)return x->directory?-1:1;return strcasecmp(x->name,y->name);}
unsigned hgb_browse(const char *p,HgbEntry *e,unsigned max,bool files){
 DIR *d=opendir(p);if(!d)return 0;struct dirent *de;unsigned n=0;
 while(n<max&&(de=readdir(d))){if(de->d_name[0]=='.')continue;char full[HGB_PATH];if(!hgb_join(full,sizeof full,p,de->d_name))continue;struct stat s;if(stat(full,&s))continue;bool dir=S_ISDIR(s.st_mode);if(!dir&&(!files||!S_ISREG(s.st_mode)))continue;setstr(e[n].path,HGB_PATH,full);setstr(e[n].name,sizeof e[n].name,de->d_name);e[n].directory=dir;n++;}
 closedir(d);qsort(e,n,sizeof *e,cmp_entry);return n;
}
static void scan(HgbLibrary *l,const char *p,bool recurse,unsigned depth){
 if(depth>16)return;
 DIR *d=opendir(p);if(!d)return;struct dirent *de;
 while(l->count<HGB_MAX_GAMES&&(de=readdir(d))){if(de->d_name[0]=='.')continue;char full[HGB_PATH];if(!hgb_join(full,sizeof full,p,de->d_name))continue;struct stat s;if(stat(full,&s))continue;
  if(S_ISDIR(s.st_mode)){if(recurse)scan(l,full,true,depth+1);continue;}
  if(!S_ISREG(s.st_mode)||!is_rom(full))continue;
  bool dup=false;for(unsigned i=0;i<l->count;i++)if(!strcmp(l->game[i].path,full)){dup=true;break;}
  if(!dup&&hgb_game_info(&l->game[l->count],full))l->count++;
 }closedir(d);
}
static int cmp_game(const void *a,const void *b){const HgbGame *x=a,*y=b;return strcasecmp(x->name,y->name);}
void hgb_library_scan(HgbLibrary *l,const HgbConfig *c){
 l->count=0;for(unsigned i=0;i<c->ndirs;i++)scan(l,c->romdirs[i],c->recursive,0);qsort(l->game,l->count,sizeof(HgbGame),cmp_game);
 char p[HGB_PATH];hgb_join(p,sizeof p,c->root,"library.tsv");FILE *f=fopen(p,"r");if(!f)return;char line[HGB_PATH+50];
 while(fgets(line,sizeof line,f)){unsigned fav,rec;int off=0;if(sscanf(line,"%u\t%u\t%n",&fav,&rec,&off)!=2||off<=0)continue;char *v=line+off;v[strcspn(v,"\r\n")]=0;for(unsigned j=0;j<l->count;j++)if(!strcmp(v,l->game[j].path)){l->game[j].favorite=fav!=0;l->game[j].recent=rec;break;}}
 fclose(f);
}
void hgb_library_save_meta(const HgbLibrary *l,const HgbConfig *c){char p[HGB_PATH];hgb_join(p,sizeof p,c->root,"library.tsv");FILE *f=fopen(p,"w");if(!f)return;for(unsigned i=0;i<l->count;i++){const HgbGame *g=&l->game[i];if(g->favorite||g->recent)fprintf(f,"%u\t%u\t%s\n",g->favorite,g->recent,g->path);}fclose(f);}
bool hgb_save_path(char *p,size_t n,const HgbConfig *c,const HgbGame *game,const Hgb *g){
 if(c->alongside){if(strlen(game->path)+5>=n)return false;setstr(p,n,game->path);char *e=strrchr(p,'.');if(!e)return false;strcpy(e,".sav");return true;}
 char name[32];snprintf(name,sizeof name,"%08" PRIX32 ".sav",g->cart.crc);return hgb_join(p,n,c->saves,name);
}
bool hgb_state_path(char *p,size_t n,const HgbConfig *c,const Hgb *g,unsigned slot){char name[48];snprintf(name,sizeof name,"%08" PRIX32 "-%u.hgs",g->cart.crc,slot);return hgb_join(p,n,c->states,name);}
bool hgb_screenshot(const Hgb *g,const char *p){FILE *f=fopen(p,"wb");if(!f)return false;fprintf(f,"P6\n160 144\n255\n");for(unsigned i=0;i<160*144;i++){uint16_t v=g->ppu.pixels[i];uint8_t rgb[3]={(v&31)*255/31,((v>>5)&31)*255/31,((v>>10)&31)*255/31};if(fwrite(rgb,1,3,f)!=3){fclose(f);return false;}}return fclose(f)==0;}
uint32_t hgb_display_color(uint16_t c,bool color,unsigned palette,unsigned correction){
 int r=(c&31)*255/31,g=((c>>5)&31)*255/31,b=((c>>10)&31)*255/31;
 if(!color&&palette){static const uint32_t palettes[2][4]={{0xa8be70,0x78934b,0x3d5f39,0x183820},{0xe4e8d8,0xa6ae9c,0x636d64,0x222a24}};unsigned i=(255-r+42)/85;if(i>3)i=3;return palettes[(palette-1)%2][i];}
 if(color&&correction){int nr=(r*75+g*18+b*7)/100,ng=(g*76+r*10+b*14)/100,nb=(b*76+g*18+r*6)/100;r=nr;g=ng;b=nb;}
 return ((uint32_t)r<<16)|((uint32_t)g<<8)|b;
}

// User-provided binary PPM artwork. Match the full ROM filename (e.g. game.gbc.ppm).
static bool ppm_token(FILE *f,char *out,size_t cap){
 int ch;size_t len=0;
 do{ch=fgetc(f);if(ch=='#'){while(ch!=EOF&&ch!='\n')ch=fgetc(f);}}while(ch!=EOF&&(ch==' '||ch=='\t'||ch=='\n'||ch=='\r'));
 while(ch!=EOF&&ch!=' '&&ch!='\t'&&ch!='\n'&&ch!='\r'){if(len+1>=cap)return false;out[len++]=ch;ch=fgetc(f);}
 if(ch=='\r'){int n=fgetc(f);if(n!='\n'&&n!=EOF)ungetc(n,f);}
 out[len]=0;return len>0;
}
bool hgb_cover_load(const HgbConfig *c,const HgbGame *g,uint8_t **rgb,unsigned *w,unsigned *h){
 *rgb=NULL;*w=*h=0;
 char p[HGB_PATH],name[HGB_PATH],token[32];const char *base=strrchr(g->path,'/');base=base?base+1:g->path;
 if(snprintf(name,sizeof name,"%s.ppm",base)>=(int)sizeof name||!hgb_join(p,sizeof p,c->covers,name))return false;
 FILE *f=fopen(p,"rb");if(!f)return false;
 bool ok=ppm_token(f,token,sizeof token)&&!strcmp(token,"P6");
 unsigned width=0,height=0;
 if(ok&&ppm_token(f,token,sizeof token))width=strtoul(token,NULL,10);else ok=false;
 if(ok&&ppm_token(f,token,sizeof token))height=strtoul(token,NULL,10);else ok=false;
 ok=ok&&ppm_token(f,token,sizeof token)&&!strcmp(token,"255")&&width>0&&height>0&&width<=512&&height<=512;
 if(!ok){fclose(f);return false;}
 size_t n=(size_t)width*height*3;uint8_t *pixels=malloc(n);ok=pixels&&fread(pixels,1,n,f)==n;fclose(f);
 if(!ok){free(pixels);return false;}
 *rgb=pixels;*w=width;*h=height;return true;
}
