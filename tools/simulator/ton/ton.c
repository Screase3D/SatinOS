#include "stub.h"
#include "../../../components/system/sys_ton.c"
int sys_wert(const char*k,int s){return s;} void sys_wert_setzen(const char*k,int w){}
const char*sys_pfad_sd(void){return "sd";} bool sys_sd_suchen(void){return true;} bool sys_speicher_platz(bool s,uint64_t*b,uint64_t*g){*b=0;*g=1<<30;return true;}
static int lese; esp_err_t board_mikro_start(void){return 0;} void board_mikro_stopp(void){} int board_mikro_lesen(int16_t*p,int n){for(int i=0;i<n;i++)p[i]=2000*sin(i*.1); if(++lese>100)sys_aufnahme_stopp(); return n;}
esp_err_t board_ton_start(int h,bool m){return 0;} void board_ton_stopp(void){} esp_err_t board_ton_schreiben(const int16_t*p,int n){return 0;}
static long spielen(int16_t*p,double*freq){long g=0;int nd=0,l=0;int n;while((n=dekodieren(p))){s_m.gespielt+=n;for(int i=0;i<n;i++){int v=p[2*i];if(l<0&&v>=0)nd++;l=v;}g+=n;}*freq=g?nd*(double)s_m.hz/g:0;stelle_melden();return g;}
int main(void){
 int16_t*p=malloc(1152*4); double f;
 einlesen(); char z[96]; for(int i=0;i<s_stand.anzahl;i++){sys_musik_name(i,z,96);printf("  %s\n",z);}
 for(int i=0;i<s_stand.anzahl;i++){ printf("%-28s ",s_liste[i]); if(!oeffnen(s_liste[i])){printf("abgelehnt: %s\n",s_stand.fehler);continue;} sys_musik_stand_t st; long g=spielen(p,&f); sys_musik_stand(&st);
  printf("Titel \"%s\" von \"%s\"  %.2f s, Ton %.0f Hz, Anzeige %d/%d s",st.titel,st.interpret,s_m.hz?(double)g/s_m.hz:0,f,st.sekunde,st.dauer);
  springen(50); g=spielen(p,&f); printf(", ab Mitte noch %.2f s\n",s_m.hz?(double)g/s_m.hz:0);}
 schliessen();
 printf("Aufnahme %d\n",sys_aufnahme_start("sd/auf.wav")); oeffnen("sd/auf.wav"); long g=spielen(p,&f); printf("  %ld Werte, %d Hz, %d Kanal, %.0f Hz\n",g,s_m.hz,s_m.kanaele,f);
 auftrag_t a={.art=A_TON,.wert=SYS_TON_HINWEIS}; ausfuehren(&a); int m=0,c=0; while(s_ton.note){memset(p,0,441*4);ton_mischen(p,441,44100,256);c++;for(int i=0;i<882;i++)if(abs(p[i])>m)m=abs(p[i]);} printf("Hinweis %d ms, Spitze %d\n",c*10,m);
 a.wert=SYS_TON_WECKER_1;ausfuehren(&a);a.wert=SYS_TON_KLICK;ausfuehren(&a);printf("Wecker bleibt: %d\n",s_ton.endlos);
}
