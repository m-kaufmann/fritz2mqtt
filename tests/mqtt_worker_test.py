"""Compile the actual measurement publisher against controlled broker IO."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'components/fritzbox_aha/mqtt_worker.cpp').read_text()
def part(first,next):return s[s.index(first):s.index(next,s.index(first))]
main=part('void FritzboxAha::mqtt_loop_()', 'void FritzboxAha::mqtt_tick_()')
for forbidden in ['esp_mqtt_client_', 'mqtt_test_(', 'mqtt_publish_state_(', 'mqtt_tick_(']:
 assert forbidden not in main,forbidden
callback=part('void FritzboxAha::mqtt_event_(', 'void FritzboxAha::mqtt_loop_()')
assert 'xSemaphoreTake' not in callback and 'portMAX_DELAY' not in callback
source=r'''
#include "runtime_config.h"
#include "aha_protocol.h"
#include "telemetry_buffer.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <iostream>
#include <set>
using namespace esphome::fritzbox_aha;
uint32_t clock_ms=1000;uint32_t web_millis(){return clock_ms;}
constexpr int portMAX_DELAY=0;
void xSemaphoreTake(int,int){}void xSemaphoreGive(int){}
bool available=true;std::set<std::string> delivered;int calls=0;
int esp_mqtt_client_enqueue(int,const char*topic,const char*,int,int,bool,bool){++calls;if(!available)return -1;delivered.insert(topic);return 1;}
int esp_mqtt_client_get_outbox_size(int){return 0;}
struct FritzboxAha {
 struct Last {int device_count=8;bool authenticated=true,connected=true;} web_last_;
 int web_mutex_=0,mqtt_client_=0;
 uint32_t web_observation_at_=1000,web_revision_=1,mqtt_last_observation_=0,mqtt_pending_metrics_=0,mqtt_outbox_bytes_=0;
 std::shared_ptr<gateway::Config> runtime_config_=std::make_shared<gateway::Config>(),mqtt_config_=runtime_config_;
 std::vector<protocol::Thermostat> web_devices_;
 gateway::TelemetryBuffer telemetry_;
 void mqtt_publish_state_();
};
'''+part('void FritzboxAha::mqtt_publish_state_()', 'bool FritzboxAha::mqtt_test_()')+r'''
int main(){FritzboxAha g;g.runtime_config_->revision=1;
 for(int i=0;i<8;++i){gateway::Device d;d.ain=std::to_string(i);d.outlet=true;
  d.state_topic=d.ain+"/state";d.power_topic=d.ain+"/power";d.energy_topic=d.ain+"/energy";d.voltage_topic=d.ain+"/voltage";d.temperature_topic=d.ain+"/temperature";
  g.runtime_config_->devices.push_back(d);protocol::Thermostat t;t.ain=d.ain;t.outlet=true;t.present="1";t.switch_state="1";t.power="1000";t.energy="5000";t.voltage="230000";t.celsius="200";g.web_devices_.push_back(t);}
 available=false;for(int n=0;n<10;++n)g.mqtt_publish_state_();
 assert(delivered.empty() && g.telemetry_.size()==40);
 available=true;for(int n=0;n<40;++n)g.mqtt_publish_state_();
 assert(delivered.size()==40 && g.telemetry_.size()==0);
 int before=calls;for(int n=0;n<10;++n)g.mqtt_publish_state_();assert(calls==before);
 available=false;++clock_ms;g.web_observation_at_=clock_ms;g.mqtt_publish_state_();assert(g.telemetry_.size()==40);
 clock_ms+=120001;g.mqtt_publish_state_();assert(g.telemetry_.size()==0);
 std::cout<<"PASS: actual MQTT publisher handles 8 outlets, backpressure, one-shot admission and freshness; main-loop/SDK boundary retained\n";
}
'''
with tempfile.TemporaryDirectory() as folder:
 p=Path(folder);(p/'publisher.cpp').write_text(source)
 subprocess.run(['clang++','-std=c++17','-fsanitize=address,undefined','-Wno-deprecated-declarations','-I',str(root/'components/fritzbox_aha'),'-I',str(root/'tests'),str(p/'publisher.cpp'),'-lexpat','-o',str(p/'publisher')],check=True)
 subprocess.run([str(p/'publisher')],check=True)
