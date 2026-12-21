#ifndef HGB_FRONTEND_H
#define HGB_FRONTEND_H
#include "hgb.h"
#define HGB_PATH 512
#define HGB_MAX_DIRS 12
#define HGB_MAX_GAMES 2048
#define HGB_MAX_FOLDERS 256
typedef struct {
 char root[HGB_PATH],romdirs[HGB_MAX_DIRS][HGB_PATH],dmg[HGB_PATH],cgb[HGB_PATH],saves[HGB_PATH],states[HGB_PATH],shots[HGB_PATH],covers[HGB_PATH];
 unsigned ndirs,scale,palette,correction,boot,model,recursive,alongside,volume;
 unsigned filter,fast;
} HgbConfig;
typedef struct {char path[HGB_PATH],name[128],title[17];bool color,only_color,favorite;unsigned recent;} HgbGame;
typedef struct {HgbGame game[HGB_MAX_GAMES];unsigned count;} HgbLibrary;
typedef struct {char path[HGB_PATH],name[128];bool directory;} HgbEntry;
void hgb_config_default(HgbConfig *c,const char *root);
bool hgb_config_load(HgbConfig *c);
bool hgb_config_save(const HgbConfig *c);
bool hgb_make_dirs(const HgbConfig *c);
bool hgb_add_dir(HgbConfig *c,const char *path);
bool hgb_join(char *out,size_t n,const char *dir,const char *file);
unsigned hgb_browse(const char *path,HgbEntry *entries,unsigned max,bool files);
void hgb_library_scan(HgbLibrary *l,const HgbConfig *c);
void hgb_library_save_meta(const HgbLibrary *l,const HgbConfig *c);
bool hgb_game_info(HgbGame *game,const char *path);
bool hgb_save_path(char *out,size_t n,const HgbConfig *c,const HgbGame *game,const Hgb *g);
bool hgb_state_path(char *out,size_t n,const HgbConfig *c,const Hgb *g,unsigned slot);
bool hgb_screenshot(const Hgb *g,const char *path);
bool hgb_cover_load(const HgbConfig *c,const HgbGame *g,uint8_t **rgb,unsigned *w,unsigned *h);
uint32_t hgb_display_color(uint16_t col,bool color,unsigned palette,unsigned correction);
#endif
