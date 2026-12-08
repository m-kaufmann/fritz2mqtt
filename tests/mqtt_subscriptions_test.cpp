#include "../components/fritzbox_aha/mqtt_subscriptions.h"
#include <cassert>
#include <iostream>
using esphome::fritzbox_aha::gateway::Subscriptions;
int main() {
  Subscriptions s;
  assert(s.due(0,100));
  s.sent(0,1,100); s.acknowledge(1,false);
  assert(s.confirmed()==0 && !s.due(0,101) && s.due(0,10100));
  s.sent(0,2,10100); s.acknowledge(1,true);
  assert(s.confirmed()==0);
  s.acknowledge(2,true);assert(s.confirmed()==1 && !s.due(0,100000));
  s.reset();assert(s.confirmed()==0 && s.due(0,100));
  for(size_t i=0;i<8;++i){s.sent(i,int(i+3),100);s.acknowledge(int(i+3),true);}
  assert(s.confirmed()==8);
  std::cout<<"PASS: subscription retry, rejected/stale acknowledgements, reset and 8 topics\n";
}
