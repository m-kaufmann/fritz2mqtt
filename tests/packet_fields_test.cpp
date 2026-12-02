#include "../components/network_path_probe/packet_fields.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace esphome::network_path_probe;
int main() {
  std::vector<uint8_t> p(74);p[12]=8;p[14]=0x45;p[16]=0;p[17]=60;p[23]=1;p[34]=8;
  assert(classify(p.data(),p.size(),0)==(IP|ECHO));
  p[34]=0;assert(classify(p.data(),p.size(),0)==(IP|REPLY));
  p[23]=6;p[47]=2;assert(classify(p.data(),54,0)==(IP|SYN));
  p[47]=18;assert(classify(p.data(),54,0)==(IP|SYNACK));
  for(size_t n=0;n<p.size();++n)classify(p.data(),n,0);
  p[14]=0x4f;for(size_t n=0;n<p.size();++n)classify(p.data(),n,0);
  p[14]=0x45;p[17]=10;assert(classify(p.data(),p.size(),0)==0);
  p.assign(42,0);p[12]=8;p[13]=6;p[15]=1;p[16]=8;p[18]=6;p[19]=4;
  const uint32_t own=0x01020304;std::memcpy(p.data()+28,&own,4);
  assert(classify(p.data(),42,own)==(ARP|CONFLICT));
  assert(classify(p.data(),42,0)==ARP);
  assert(classify(p.data(),41,own)==0);
  puts("PASS: bounded Ethernet/IP/ICMP/TCP/ARP metadata parsing, truncation and conflicts");
}
