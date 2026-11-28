#include <cstdio>
#include <cassert>
#include <string>
#include <vector>
#include "trunktrackercontroller.h"
struct Log : TTActions {
  std::vector<std::string> ev; double lo=850e6, hi=870e6; std::vector<bool> aud=std::vector<bool>(8,false);
  bool canTune(int, double f) const override { return f>=lo && f<=hi; }
  void tune(int c,double f,bool t) override { char b[80]; snprintf(b,80,"tune %d %.4f%s",c,f*1e-6,t?" tdma":""); ev.push_back(b);}  
  void release(int c) override { ev.push_back("release "+std::to_string(c)); }
  void setAudible(int c,bool a) override { aud[c]=a; ev.push_back(std::string(a?"audio on ":"audio off ")+std::to_string(c)); }
  void tuneControl(double f) override { char b[64]; snprintf(b,64,"cc %.4f",f*1e-6); ev.push_back(b);}  
  void callStarted(const TTCall& c) override { ev.push_back("start TG"+std::to_string(c.m_talkgroup)+" ch"+std::to_string(c.m_voiceChannel)+" "+c.m_status+" p"+std::to_string(c.m_priority)); }
  void callUpdated(const TTCall&) override {}
  void callEnded(const TTCall& c) override { ev.push_back("end TG"+std::to_string(c.m_talkgroup)+" "+c.m_status); }
  bool has(const std::string& s){ for(auto&e:ev) if(e==s) return true; return false; }
  void dump(){ for(auto&e:ev) printf("    %s\n",e.c_str()); }
};
static TTGrant G(uint32_t tg,double f,uint32_t src=0,bool upd=false,int slot=0,bool tdma=false){ TTGrant g; g.m_protocol="P25"; g.m_talkgroup=tg; g.m_frequencyHz=f; g.m_source=src; g.m_update=upd; g.m_slot=slot; g.m_tdma=tdma; return g; }
static const bool V1[2]={true,false}, V0[2]={false,false}, V2[2]={false,true}; static const uint32_t Z[2]={0,0};
#define CHECK(x) do{ if(!(x)){ printf("FAIL %s line %d\n",#x,__LINE__); L.dump(); return 1;} }while(0)
int main(){
  int n=0;
  { Log L; TTController c(L); c.setVoiceChannelCount(2); // 1 follow, hang, release
    c.onGrant(G(10208,851.2125e6,2010651),1000); CHECK(L.has("tune 0 851.2125")); CHECK(L.has("start TG10208 ch0 followed p100"));
    c.onVoiceStatus(0,true,V1,Z,Z,1200); CHECK(L.has("audio on 0"));
    c.tick(2000); CHECK(!L.has("end TG10208 ended"));
    c.tick(2800); CHECK(L.has("end TG10208 ended")); CHECK(L.has("release 0")); CHECK(L.has("audio off 0")); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(1); // 2 not heard
    c.onGrant(G(1,851.0e6),0); c.tick(2000); CHECK(!L.has("end TG1 not heard")); c.tick(3100); CHECK(L.has("end TG1 not heard")); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(1); TTAlias a; a.m_min=a.m_max=999; a.m_priority=TTAlias::DoNotMonitor; c.getAliases().add(a); // 3 lockout logged once
    c.onGrant(G(999,851.0e6),0); c.onGrant(G(999,851.0e6),500); int cnt=0; for(auto&e:L.ev) if(e.rfind("start",0)==0 && e.find("ignored: do not monitor")!=std::string::npos) cnt++; CHECK(cnt==1); CHECK(!L.has("tune 0 851.0000")); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(2); TTAlias a; a.m_min=a.m_max=10208; a.m_priority=1; a.m_name="ECSO Dispatch"; c.getAliases().add(a); // 4 preempt
    c.onGrant(G(500,851.1e6),0); c.onGrant(G(501,851.2e6),0); c.onGrant(G(10208,851.3e6),10);
    CHECK(L.has("end TG500 pre-empted")); CHECK(L.has("tune 0 851.3000")); CHECK(L.has("start TG10208 ch0 followed p1")); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(3); TTAlias a; a.m_min=a.m_max=10; a.m_priority=10; c.getAliases().add(a); TTAlias b; b.m_min=b.m_max=50; b.m_priority=50; c.getAliases().add(b); // 5 single audio by priority
    c.onGrant(G(50,851.1e6),0); c.onVoiceStatus(0,true,V1,Z,Z,10); CHECK(L.aud[0]);
    c.onGrant(G(10,851.2e6),20); c.onVoiceStatus(1,true,V1,Z,Z,30); CHECK(L.aud[1] && !L.aud[0]);
    c.onVoiceStatus(0,true,V1,Z,Z,1000); c.tick(1600); CHECK(L.has("end TG10 ended")); CHECK(L.aud[0] && !L.aud[1]); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(1); TTAlias a; a.m_min=a.m_max=10208; a.m_priority=5; c.getAliases().add(a); // 6 patch priority
    uint32_t m[3]={10208,10218,0}; c.onPatch(65000,m,true); CHECK(c.priorityOf(65000)==5);
    c.getConfig(); TTController::Config cf=c.getConfig(); cf.m_followUnlisted=false; c.setConfig(cf); CHECK(c.priorityOf(10218)==TTAlias::DoNotMonitor); CHECK(c.priorityOf(65000)==5);
    uint32_t d[3]={10208,0,0}; c.onPatch(65000,d,false); CHECK(c.priorityOf(65000)==TTAlias::DoNotMonitor); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(2); // 7 update, talker change
    c.onGrant(G(7,851.5e6,100),0); c.onGrant(G(7,851.5e6,0,true),100); int starts=0; for(auto&e:L.ev) if(e.rfind("start",0)==0) starts++; CHECK(starts==1);
    c.onGrant(G(7,851.5e6,200),200); CHECK(L.has("end TG7 next talker")); int tunes=0; for(auto&e:L.ev) if(e.rfind("tune",0)==0) tunes++; CHECK(tunes==1); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(2); // 8 TDMA both slots on one channel
    c.onGrant(G(1,852.0e6,0,false,1,true),0); c.onGrant(G(2,852.0e6,0,false,2,true),10);
    CHECK(L.has("start TG1 ch0 followed p100")); CHECK(L.has("start TG2 ch0 followed p100")); int tunes=0; for(auto&e:L.ev) if(e.rfind("tune",0)==0) tunes++; CHECK(tunes==1);
    c.onVoiceStatus(0,true,V2,Z,Z,100); c.tick(3500); CHECK(L.has("end TG1 not heard")); CHECK(!L.has("end TG2 not heard")); n++; }
  { Log L; TTController c(L); c.setControlFrequencies({851.0125e6,851.2625e6}); // 9 CC hunt
    c.tick(1); CHECK(L.has("cc 851.0125")); c.onControlActivity(1000); c.tick(5500); CHECK(!L.has("cc 851.2625")); c.tick(6100); CHECK(L.has("cc 851.2625")); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(1); // 10 out of span
    c.onGrant(G(3,860.5e6),0); L.hi=860e6; c.onGrant(G(4,869.0e6),10); CHECK(L.has("start TG4 ch-1 no free voice channel p100")); n++; }
  { Log L; TTController c(L); c.setVoiceChannelCount(1); // 11 encrypted ignored, unit calls ignored by default
    TTGrant g=G(8,851.0e6); g.m_encrypted=true; c.onGrant(g,0); CHECK(L.has("start TG8 ch-1 ignored: encrypted p100"));
    TTGrant u=G(123456,851.1e6,654321); u.m_group=false; c.onGrant(u,0); CHECK(L.has("start TG123456 ch-1 ignored: unit call p-1")); n++; }
  printf("%d scenarios OK\n",n);
}
