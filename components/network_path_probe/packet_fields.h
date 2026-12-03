#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace esphome::network_path_probe {
enum Field : uint32_t { IP=1, ARP=2, ECHO=4, REPLY=8, SYN=16, SYNACK=32, CONFLICT=64 };
// Ethernet metadata only. No payloads, strings, allocation or logging in callbacks.
inline uint32_t classify(const uint8_t *p,size_t n,uint32_t own_ip) {
  if(!p || n<14) return 0;
  const uint16_t type=uint16_t(p[12])<<8|p[13];
  if(type==0x0806) {
    if(n<42 || p[14]!=0 || p[15]!=1 || p[16]!=8 || p[17]!=0 || p[18]!=6 || p[19]!=4) return 0;
    uint32_t sender=0;std::memcpy(&sender,p+28,4);
    // Own-source ARP received from another Ethernet source: possible duplicate IP.
    return ARP | (own_ip && sender==own_ip ? CONFLICT : 0);
  }
  if(type!=0x0800 || n<34 || p[14]>>4!=4) return 0;
  const size_t ihl=(p[14]&15)*4;
  if(ihl<20 || n<14+ihl) return 0;
  const size_t total=size_t(p[16])<<8|p[17];
  if(total<ihl) return 0;
  // Metadata may be a deliberately truncated 54-byte header snapshot.
  n=n<14+total?n:14+total;
  if((p[20]&0x1f) || p[21]) return IP;
  const auto *body=p+14+ihl;const size_t available=n-14-ihl;
  if(p[23]==1 && available>=8) return IP | (body[0]==8?ECHO:body[0]==0?REPLY:0);
  if(p[23]==6 && available>=14 && (body[13]&2)) return IP | (body[13]&16?SYNACK:SYN);
  return IP;
}
}
