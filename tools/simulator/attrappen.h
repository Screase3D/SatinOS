#include <time.h>
#include <stdbool.h>
#include "lvgl.h"
#include "sys_wlan.h"
#include "sys_update.h"
#include "sys_ton.h"
#include "sys_info.h"
extern time_t s_jetzt; extern uint32_t s_tick; extern long s_ms; extern int s_licht; extern int s_ton_zuletzt, s_ton_stopps; extern bool s_sd_da;
extern sys_wlan_stand_t s_wl; extern sys_update_stand_t s_up; extern sys_musik_stand_t s_mu; extern bool s_neustart;
#include "sys_terminal.h"
extern sys_term_stand_t s_term; extern char s_gesendet[4000]; void term_zeigt(const char *t); void term_server(const sys_server_t *s);
void web_text(const char *t); extern int s_weck_laut, s_daneben_x, s_daneben_y; bool finger_wartet(void); void finger_roh(int x, int y, bool liegt);
#include "sys_pc.h"
extern sys_pc_stand_t s_pc; extern sys_pc_wunsch_t s_pc_wunsch; extern int s_pc_antwort, s_pc_gekoppelt; extern bool s_pc_frei; extern char s_pc_post[400]; extern int s_pc_finger_n; void pc_werte(bool alle); void pc_bild(void);
const uint16_t *pc_punkte(void);
