// Kiem thu bo doc DHT22 tren PC voi duong day gia lap (dang song theo datasheet AM2302)
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <vector>
#include <random>
#include <cassert>
#define LOW 0
#define HIGH 1
#define OUTPUT 1
#define INPUT_PULLUP 2
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
static double now_us=0, crit0=0, critMax=0; static uint32_t MHZ=240; static double rdCost=0.45;   // gia 1 lan digitalRead (us)
#define portENTER_CRITICAL(m) (crit0=now_us)
#define portEXIT_CRITICAL(m) (critMax=std::max(critMax,now_us-crit0))
struct Seg{double t; int lvl;}; static std::vector<Seg> wave; static double rel=0; static int drive=-1; static int stuck=-1; static bool present=true;
static std::mt19937 rng(7);
static uint8_t fr[5]; static double jit=0, slowRise=0; static int dropFrom=-1; static double glitchAt=-1,glitchW=1.5,resp=30;
static void build(){ wave.clear(); auto J=[&](double v){ return v+std::uniform_real_distribution<double>(-jit,jit)(rng); };
  double t=J(resp); wave.push_back({0,1}); wave.push_back({t,0}); t+=J(80); wave.push_back({t+slowRise,1}); t+=J(80); 
  for(int i=0;i<40;i++){ if(dropFrom>=0&&i>=dropFrom) return wave.push_back({t,1}),void(); wave.push_back({t,0}); t+=J(50); wave.push_back({t+slowRise,1}); t+=(fr[i/8]>>(7-i%8)&1)?J(70):J(27); }
  wave.push_back({t,0}); t+=J(50); wave.push_back({t+slowRise,1}); }
static int line(){ if(stuck>=0) return stuck; if(drive>=0) return drive; if(!present) return 1; double x=now_us-rel; int l=1; for(auto&s:wave){ if(s.t<=x) l=s.lvl; else break; } if(glitchAt>=0&&x>glitchAt&&x<glitchAt+glitchW) return !l; return l; }
static void pinMode(int,int m){ now_us+=1; if(m==OUTPUT) drive=1; else { if(drive>=0){ rel=now_us; build(); } drive=-1; } }
static void digitalWrite(int,int v){ now_us+=0.3; if(drive>=0) drive=v; }
static int digitalRead(int){ now_us+=rdCost; return line(); }
static void delay(int ms){ now_us+=ms*1000.0; } static void delayMicroseconds(int us){ now_us+=us; }
static uint32_t getCpuFrequencyMhz(){ return MHZ; }
struct { uint32_t getCycleCount(){ now_us+=0.03; return (uint32_t)(uint64_t)(now_us*MHZ); } } ESP;
#include "../LoSay_Controller_S3/dht22.h"
static void setv(double t,double h){ int H=(int)lround(h*10),T=(int)lround(fabs(t)*10); fr[0]=H>>8;fr[1]=H;fr[2]=(T>>8)|(t<0?0x80:0);fr[3]=T;fr[4]=fr[0]+fr[1]+fr[2]+fr[3]; }
int main(){ Dht22 d(21); d.begin(); float t,h; int bad=0,n=0; int fails=0;
 #define CK(x) do{ if(!(x)){fails++; printf("SAI: %s (dong %d)\n",#x,__LINE__);} }while(0)
 // 1) quet toan dai do, co jitter, nhieu toc do doc chan va xung CPU
 for(double c: {0.15,0.3,0.45,0.8,1.5}) for(uint32_t m: {80u,160u,240u}) for(int k=0;k<4000;k++){ rdCost=c; MHZ=m; jit=5; slowRise=(k%3)*1.5; resp=20+(k%19)*10; double T=-20+std::uniform_real_distribution<double>(0,100)(rng),H=std::uniform_real_distribution<double>(1,100)(rng); setv(T,H); now_us+=2e6; n++; uint8_t e=d.read(t,h); if(e||fabs(t-T)>0.051||fabs(h-H)>0.051) bad++; }
 printf("doc dung %d / %d mau (jitter +-5us, suon len cham toi 3us, cam bien tra loi sau 20-200us, 80-240 MHz)\n",n-bad,n); CK(bad==0);
 rdCost=0.45; MHZ=240; jit=2; slowRise=0; resp=30;
 critMax=0; setv(60,35); d.read(t,h); printf("khoa ngat khi doc binh thuong: %.2f ms\n",critMax/1000);
 // 2) khong co cam bien / day cham GND / cham 3V3
 critMax=0; present=false; CK(d.read(t,h)==DHT22_NO_REPLY); printf("khong cam cam bien: %.2f ms\n",critMax/1000); present=true;
 critMax=0; stuck=0; CK(d.read(t,h)==DHT22_NO_REPLY); printf("day DATA cham GND: %.2f ms\n",critMax/1000); stuck=1; CK(d.read(t,h)==DHT22_NO_REPLY); stuck=-1;
 // 3) mat tin hieu o moi vi tri bit
 double worst=0; for(int i=0;i<40;i++){ dropFrom=i; critMax=0; uint8_t e=d.read(t,h); CK(e==(i?DHT22_LOST:DHT22_NO_REPLY)); worst=std::max(worst,critMax);} dropFrom=-1; printf("mat tin hieu giua chung: khoa ngat lau nhat %.2f ms (gioi han watchdog 300 ms)\n",worst/1000); CK(worst<10000);
 // 4) xung nhieu dao muc, rong 0.5..15 us, o vi tri bat ky: khong duoc tra ve gia tri SAI
 int wrong=0,okc=0,errc=0; for(int i=0;i<200000;i++){ double T=std::uniform_real_distribution<double>(20,80)(rng),H=std::uniform_real_distribution<double>(5,95)(rng); setv(T,H); glitchW=std::uniform_real_distribution<double>(0.5,15)(rng); glitchAt=std::uniform_real_distribution<double>(0,5200)(rng); uint8_t e=d.read(t,h); if(e) errc++; else if(fabs(t-T)>0.051||fabs(h-H)>0.051) wrong++; else okc++; } glitchAt=-1;
 printf("co xung nhieu: doc dung %d, bao loi %d, SAI GIA TRI %d / 200000\n",okc,errc,wrong); CK(wrong==0);
 // 5) toan so 0
 for(int i=0;i<5;i++) fr[i]=0;
 CK(d.read(t,h)==DHT22_ZERO);
 puts(fails?"CO LOI":"OK - bo doc DHT22 dat"); return fails; }
