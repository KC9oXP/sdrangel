#include <cstdio>
#include <cassert>
#include <cmath>
#include "dsdp25trunking.h"
typedef DSDP25Trunking::Event E;
static void tsbk(DSDP25Trunking& t, std::initializer_list<int> v){ uint8_t b[12]={0}; int i=0; for(int x:v) b[i++]=x; bool g; std::string s=t.parseTSBK(b,g); printf("  %s\n", s.c_str()); }
int main(){ setvbuf(stdout,NULL,_IONBF,0);
  DSDP25Trunking t; std::vector<E> ev;
  // IDEN_UP (0x3D): iden 1, bw, offset, spacing 12.5kHz=100*125, base 851.0125 MHz /5 = 170202500
  // fields: iden 4 bits @63, bw 9 bits, offset 9 bits, spacing 10 @41, base 32 @31
  uint64_t args = (1ULL<<60) | (0x0ULL<<51) | (0ULL<<42) | (100ULL<<32) | 170202500ULL;
  uint8_t b[12]={0}; b[0]=0x3D; b[1]=0; for(int i=0;i<8;i++) b[2+i]=(args>>(56-8*i))&0xFF;
  bool g; printf("  %s\n", t.parseTSBK(b,g).c_str());
  // NET_STS 0x3B: LRA b2, WACN 20 bits b3..b5hi, sysid 12 bits
  tsbk(t,{0x3B,0x00,0x00, 0xBE,0xE0,0x06,0xBD, 0x10,0x05, 0x00});
  // RFSS_STS 0x3A: LRA, sysid(b3 low nibble,b4), rfss b5, site b6, channel b7..b8
  tsbk(t,{0x3A,0x00,0x00, 0x06,0xBD, 0x01, 0x14, 0x10,0x05, 0x00});
  // GRP_V_CH_GRANT 0x00: svc 0x40 (encrypted)? use 0x82 emergency prio2, channel 0x1010 (iden1 ch 16), group 10208, src 2010651
  tsbk(t,{0x00,0x00,0x82, 0x10,0x10, 10208>>8, 10208&0xFF, (2010651>>16)&0xFF,(2010651>>8)&0xFF,2010651&0xFF});
  // GRP_V_CH_GRANT_UPDT 0x02: two different
  tsbk(t,{0x02,0x00, 0x10,0x20, 12722>>8,12722&0xFF, 0x10,0x30, 12723>>8,12723&0xFF});
  // Motorola patch add: SG 65000 TG 10208 10218 0
  tsbk(t,{0x00,0x90, 65000>>8,65000&0xFF, 10208>>8,10208&0xFF, 10218>>8,10218&0xFF, 0,0});
  // Motorola patch grant
  tsbk(t,{0x02,0x90,0x00, 0x10,0x40, 65000>>8,65000&0xFF, 0,0,7});
  t.takeEvents(ev);
  const char* k[]={"Grant","GrantUpdate","NetworkStatus","SiteStatus","PatchAdd","PatchDelete"};
  for(auto&e:ev) printf("%-13s f=%.4f ch=%04X tg=%u src=%u enc=%d emer=%d pri=%d wacn=%05X sys=%X rfss=%d site=%d m=%u,%u | %s\n",k[e.m_kind],e.m_frequencyHz*1e-6,e.m_channel,e.m_talkgroup,e.m_source,e.m_encrypted,e.m_emergency,e.m_priority,e.m_wacn,e.m_sysid,e.m_rfss,e.m_site,e.m_members[0],e.m_members[1],e.m_text.c_str());
  printf("n=%zu\n", ev.size()); assert(ev.size()==7);
  assert(ev[2].m_kind==E::Grant && ev[2].m_talkgroup==10208 && ev[2].m_source==2010651 && ev[2].m_emergency && ev[2].m_priority==2);
  assert(std::fabs(ev[2].m_frequencyHz-(851.0125e6+16*12.5e3))<1);
  assert(ev[0].m_wacn==0xBEE00 && ev[0].m_sysid==0x6BD);
  assert(ev[5].m_kind==E::PatchAdd && ev[5].m_talkgroup==65000 && ev[5].m_members[1]==10218);
  assert(ev[6].m_kind==E::Grant && ev[6].m_talkgroup==65000 && ev[6].m_source==7);
  printf("OK\n");
}
