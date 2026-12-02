#include "../components/fritzbox_aha/network_health.h"
#include <cassert>
#include <iostream>
using esphome::fritzbox_aha::gateway::NetworkHealth;
int main(){NetworkHealth h;
 assert(!h.due(299999,0,9,9,false));
 assert(!h.due(400000,390000,9,9,false)); // genuine recent packet wins
 assert(!h.due(400000,0,2,9,false));
 assert(!h.due(400000,0,9,2,false));
 assert(!h.due(400000,0,9,9,true)); // OTA/scan/AP/auth/write guard
 assert(h.due(400000,0,3,3,false));h.restarted(400000);
 assert(!h.due(1299999,0,9,9,false));
 assert(h.due(1300000,0,9,9,false));
 std::cout<<"PASS: recovery requires sustained silence, two failure sources, guard and cooldown\n";
}
