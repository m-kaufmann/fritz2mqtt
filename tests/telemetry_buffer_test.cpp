#include "../components/fritzbox_aha/telemetry_buffer.h"
#include <cassert>
#include <iostream>
#include <set>
using esphome::fritzbox_aha::gateway::TelemetryBuffer;
int main(){
 TelemetryBuffer q;
 for(int i=0;i<40;++i)assert(q.put("device/"+std::to_string(i),"1",100));
 assert(!q.put("overflow","1",100));
 assert(q.put("device/39","2",200));
 std::set<std::string> delivered;
 for(int tick=0;tick<40;++tick){
  // Slow broker accepts one pending topic each round. No accepted topic is re-added.
  auto item=*q.front();delivered.insert(item.topic);
  if(item.topic=="device/39")assert(item.payload=="2");q.accepted();
 }
 assert(delivered.size()==40 && q.size()==0);
 assert(q.put("old","1",100));assert(q.put("new","2",120000));q.expire(120101);
 assert(q.size()==1 && q.front()->topic=="new");
 q.clear();assert(q.put("wrap","1",UINT32_MAX-1000));q.expire(1000);assert(q.size()==1);
 q.expire(121000);assert(q.size()==0);
 std::cout<<"PASS: telemetry FIFO progress, latest waiting value, capacity, age and wrap\n";
}
