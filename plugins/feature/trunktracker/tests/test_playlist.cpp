#include <cstdio>
#include <cassert>
#include <fstream>
#include <sstream>
#include "trunktrackerplaylist.h"
int main(){ std::ifstream f("playlist_sample.xml"); std::stringstream ss; ss<<f.rdbuf(); TTPlaylist p; std::string err;
 bool ok=TTPlaylistReader::parse(ss.str(),p,err); printf("ok=%d err=%s aliases=%zu channels=%zu lists=%zu\n",ok,err.c_str(),p.m_aliases.size(),p.m_channels.size(),p.m_aliasLists.size());
 for(auto&a:p.m_aliases) printf("  [%s] %s %u-%u radio=%d proto=%s prio=%d rec=%d group=%s color=%s\n",a.first.c_str(),a.second.m_name.c_str(),a.second.m_min,a.second.m_max,a.second.m_radio,a.second.m_protocol.c_str(),a.second.m_priority,a.second.m_record,a.second.m_group.c_str(),a.second.m_color.c_str());
 for(auto&c:p.m_channels){ printf("  ch %s/%s/%s list=%s dec=%s mod=%s en=%d f=",c.m_system.c_str(),c.m_site.c_str(),c.m_name.c_str(),c.m_aliasList.c_str(),c.m_decoder.c_str(),c.m_modulation.c_str(),c.m_enabled); for(double x:c.m_frequencies) printf("%.4f ",x*1e-6); printf("\n"); }
 assert(ok && p.m_aliases.size()==5 && p.m_channels.size()==2);
 auto s=p.aliasesOf("SAFE-T","APCO25"); assert(s.size()==4);
 assert(s[0].m_priority==1 && s[0].m_record && s[0].m_color=="#0000FF");
 assert(s[1].m_name=="Fire D1 & EMS" && s[1].m_min==12722);
 assert(s[2].m_min==60000 && s[2].m_max==60999 && s[2].m_priority==-1);
 assert(s[3].m_radio && s[3].m_min==2010651);
 assert(p.m_channels[0].m_frequencies.size()==2 && p.m_channels[1].m_frequencies[0]==460500000.0);
 TTAliasTable t; for(auto&a:s) t.add(a); assert(t.lookup(60500,false)->m_priority==-1); assert(t.lookup(2010651,true)); assert(!t.lookup(2010651,false));
 std::string bad; TTPlaylist q; assert(!TTPlaylistReader::parse("<foo/>",q,bad)); printf("OK (%s)\n",bad.c_str()); }
