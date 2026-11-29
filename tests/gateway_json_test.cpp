#include "gateway_json.h"
#include <cassert>
#include <iostream>
int main() {
  auto body=esphome::fritzbox_aha::gateway::build_json([](JsonObject r){
    auto devices=r["devices"].to<JsonArray>();
    for(int i=0;i<8;++i){
      auto d=devices.add<JsonObject>();d["name"]="Thermostat";
      d["topic"]=std::string(150,'a');d["diagnostic"]=std::string(600,'b');
    }
  });
  assert(body.size()>5120);
  JsonDocument parsed;
  assert(!deserializeJson(parsed,body));
  assert(parsed["devices"].size()==8);
  auto oversized=esphome::fritzbox_aha::gateway::build_json([](JsonObject r){r["x"]=std::string(65536,'x');});
  assert(oversized.empty());
  std::cout<<"PASS: complete large gateway JSON, eight devices and explicit size failure\n";
}
