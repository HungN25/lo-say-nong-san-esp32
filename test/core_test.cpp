#include "../LoSay_Controller_S3/dryer_core.h"
#include <cassert>
#include <cstdio>
#include <string>

struct Plant {            // mo hinh nhiet don gian: buong say + do tre cam bien
  double T=30, Ts=30, Ta=30, C=5000, R=0.30, Pmax=200, tauS=15;
  void step(double u, double dt){ T += dt*((Pmax*u/100.0) - (T-Ta)/R)/C; Ts += dt*(T-Ts)/tauS; }
};

static void sim(const char* name, float sv, double C, double R, float kp, float ki, float kd, bool csv=false){
  DryerCore d; d.cfg.kp=kp; d.cfg.ki=ki; d.cfg.kd=kd;
  assert(d.setParams(sv, 0, 720, LS_PRESET_CUSTOM)==LS_ACK_OK);
  Plant p; p.C=C; p.R=R;
  d.onSample(true, p.Ts, 70, 2);
  assert(d.start()==LS_ACK_OK);
  double peak=0, tReach=-1, sumAbs=0; int n=0; FILE* f = csv? fopen("pid.csv","w"):nullptr;
  for (int k=0;k<5400;k++){            // 3 gio, buoc 2 s
    for(int i=0;i<20;i++) p.step(d.output(), 0.1);
    float meas = roundf(p.Ts*10)/10;   // DHT22 phan giai 0.1 do
    d.onSample(true, meas, 40, 2);
    if (meas>peak) peak=meas;
    if (tReach<0 && meas>=sv-0.5) tReach=k*2;
    if (k>3600){ sumAbs += fabs(meas-sv); n++; }
    if (f && k%15==0) fprintf(f,"%d,%.1f,%.0f\n",k*2,meas,d.output());
    assert(d.state()==LS_RUN);
  }
  if(f) fclose(f);
  double maxSS = 30 + 200*R;
  printf("%-28s SV=%2.0f  dat sau %5.0f s  dinh %.1f (vot %.1f)  sai so on dinh TB %.2f  PWM cuoi %3.0f%%  (Tmax ly thuyet %.0f)\n",
         name, sv, tReach, peak, peak-sv, n? sumAbs/n:0, d.output(), maxSS);
}

int main(){
  // ---------- 1. giao thuc ----------
  LsStatus s{}; s.state=LS_RUN; s.fault=0; s.done=0; s.sensorOk=true; s.t=58.4f; s.h=32.6f; s.sv=60; s.hs=18;
  s.tmin=480; s.elapsed=5123; s.pwm=62; s.preset=0; s.wifi=LS_W_CONNECTED; s.seq=7; s.lock=1;
  char body[LS_MAX_FRAME], frame[LS_MAX_FRAME+8];
  ls_fmt_status(body,sizeof(body),s);
  size_t n = ls_frame(frame,sizeof(frame),body); assert(n>0);
  printf("khung S : %s", frame);
  LsRx rx; bool got=false; std::string noise = std::string("xx\n$garbage*00\n") + frame;
  for(char c: noise) if(rx.feed(c)) got=true;
  assert(got && rx.badFrames==1);
  char* f[LS_MAX_FIELDS]; int nf = ls_split(rx.buf,f,LS_MAX_FIELDS);
  LsStatus r{}; assert(f[0][0]=='S' && ls_parse_status(f,nf,r));
  assert(r.state==LS_RUN && fabsf(r.t-58.4f)<0.01 && fabsf(r.h-32.6f)<0.01 && r.sv==60 && r.hs==18 && r.tmin==480 && r.elapsed==5123 && r.pwm==62 && r.wifi==2 && r.seq==7 && r.lock==1 && r.sensorOk);
  // khung bi hong 1 ky tu phai bi loai
  std::string bad = frame; bad[5] = (bad[5]=='1')?'2':'1'; got=false; for(char c: bad) if(rx.feed(c)) got=true; assert(!got);
  // Wi-Fi voi SSID / mat khau co dau phay, dau sao, tieng Viet
  LsWifiInfo w{}; w.sta=2; snprintf(w.ssid,sizeof w.ssid,"Nhà, Tôi*5G"); snprintf(w.ip,sizeof w.ip,"192.168.1.50"); w.rssi=-61;
  snprintf(w.apSsid,sizeof w.apSsid,"LoSay-1A2B"); snprintf(w.apPass,sizeof w.apPass,"a,b*c$123456789012345678901234567890123456789012345678901234567"); snprintf(w.apIp,sizeof w.apIp,"192.168.4.1");
  int bl = ls_fmt_wifi(body,sizeof(body),w); assert(bl>0 && bl<(int)sizeof(body));
  assert(ls_frame(frame,sizeof(frame),body)>0); got=false; for(char* c=frame;*c;c++) if(rx.feed(*c)) got=true; assert(got);
  nf=ls_split(rx.buf,f,LS_MAX_FIELDS); LsWifiInfo w2{}; assert(ls_parse_wifi(f,nf,w2));
  assert(!strcmp(w.ssid,w2.ssid) && !strcmp(w.apPass,w2.apPass) && w2.rssi==-61 && !strcmp(w2.ip,"192.168.1.50"));
  printf("khung W : dai %d byte (toi da %d) - OK\n", bl, LS_MAX_FRAME);
  assert(ls_fix_time(5)==10 && ls_fix_time(124)==120 && ls_fix_time(125)==130 && ls_fix_time(9999)==720);

  // ---------- 2. may trang thai / an toan ----------
  { DryerCore d;
    assert(d.start()==LS_ACK_SENSOR);                       // chua co cam bien -> khong cho chay
    d.onSample(true,30,70,2); assert(d.state()==LS_IDLE && d.output()==0);   // sau khoi dong: suoi tat
    assert(d.setParams(80,18,480,0)==LS_ACK_RANGE && d.setParams(60,3,480,0)==LS_ACK_RANGE && d.setParams(60,0,480,0)==LS_ACK_OK);
    assert(d.setPid(9,0,0)==LS_ACK_RANGE && d.setPid(6,0.03f,20)==LS_ACK_OK);
    assert(d.start()==LS_ACK_OK); d.onSample(true,30,70,2); assert(d.output()==100);
    for(int i=0;i<4;i++) d.onSample(false,NAN,NAN,2); assert(d.state()==LS_RUN);           // 4 lan loi: van chay
    d.onSample(false,NAN,NAN,2); assert(d.state()==LS_FAULT && d.fault()==LS_F_SENSOR && d.output()==0 && d.fanOn());
    assert(d.start()==LS_ACK_FAULT && d.acknowledge()==LS_ACK_SENSOR);
    d.onSample(true,31,70,2); assert(d.acknowledge()==LS_ACK_OK && d.state()==LS_IDLE);
    for(int i=0;i<70;i++) d.onSample(true,31,70,2); assert(!d.fanOn());                    // quat tat sau 2 phut
  }
  { DryerCore d; d.onSample(true,30,60,2); d.setParams(50,0,480,255); d.start();           // qua nhiet tuong doi
    for(float t=30;t<=50;t+=1) d.onSample(true,t,50,2); assert(d.state()==LS_RUN);
    for(float t=50;t<62;t+=2) d.onSample(true,t,50,2); assert(d.state()==LS_RUN);
    d.onSample(true,62.5f,50,2); assert(d.state()==LS_FAULT && d.fault()==LS_F_OVERTEMP && d.output()==0);
  }
  { DryerCore d; d.onSample(true,30,60,2); d.onSample(true,81,60,2); assert(d.state()==LS_IDLE);   // 1 mau nhay: bo qua
    d.onSample(true,81,60,2); assert(d.state()==LS_FAULT && d.fault()==LS_F_OVERTEMP); }           // qua nhiet tuyet doi
  { DryerCore d; d.onSample(true,30,80,2); d.setParams(40,20,10,255); d.start();                   // het gio
    int k=0; while(d.state()==LS_RUN && k<1000){ d.onSample(true,35,80,2); k++; }
    assert(d.state()==LS_DONE && d.doneWhy()==LS_D_TIME && k==300 && d.output()==0 && d.fanOn()); 
    assert(d.start()==LS_ACK_OK); d.stop(); assert(d.doneWhy()==LS_D_USER); assert(d.acknowledge()==LS_ACK_OK && d.state()==LS_IDLE); }
  { DryerCore d; d.onSample(true,30,80,2); d.setParams(40,20,720,255); d.start();                  // dat do am
    int k=0; for(;k<200;k++) d.onSample(true,39,15,2);       // 400 s: chua du 10 phut -> chua ket thuc
    assert(d.state()==LS_RUN);
    while(d.state()==LS_RUN && k<2000){ d.onSample(true,39,15,2); k++; }
    assert(d.doneWhy()==LS_D_HUMID); printf("ket thuc theo do am sau %d s (>= 600 + 120)\n", k*2); assert(k*2>=716 && k*2<=724);
    DryerCore e; e.onSample(true,30,80,2); e.setParams(60,20,30,255); e.start();                   // chua dat nhiet -> khong xet do am
    k=0; while(e.state()==LS_RUN && k<2000){ e.onSample(true,45,15,2); k++; } assert(e.doneWhy()==LS_D_TIME);
  }
  printf("may trang thai / an toan: OK\n\n");

  // ---------- 3. PID voi mo hinh nhiet ----------
  sim("mac dinh, tu 105 L",        60, 5000, 0.30, DRY_DEF_KP, DRY_DEF_KI, DRY_DEF_KD, true);
  sim("mac dinh, SV thap",         40, 5000, 0.30, DRY_DEF_KP, DRY_DEF_KI, DRY_DEF_KD);
  sim("mac dinh, tu nhe (it hang)",60, 2000, 0.30, DRY_DEF_KP, DRY_DEF_KI, DRY_DEF_KD);
  sim("mac dinh, tu nang (day)",   55, 12000,0.25, DRY_DEF_KP, DRY_DEF_KI, DRY_DEF_KD);
  sim("mac dinh, thieu cong suat", 70, 5000, 0.15, DRY_DEF_KP, DRY_DEF_KI, DRY_DEF_KD);
  return 0;
}
