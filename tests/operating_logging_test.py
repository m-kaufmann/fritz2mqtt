"""Exercise the production recovery loop without development instrumentation.

Simulated clock and WiFi replace hardware IO; recovery guards and logging are
compiled directly from network_health.cpp. No gateway/network is contacted.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
component = root / 'components/fritzbox_aha'
source = (component / 'network_health.cpp').read_text()
method = source[source.index('void FritzboxAha::network_health_tick_()'):]
harness = r'''
#include "network_health.h"
#include <atomic>
#include <cassert>
#include <functional>
#include <iostream>
uint32_t clock_ms=0;uint32_t now_ms(){return clock_ms;}
constexpr int pdTRUE=1;
bool mutex_available=true;int warnings=0;
int xSemaphoreTake(int,int){return mutex_available;}
void xSemaphoreGive(int){}
#define ESP_LOGW(...) (++warnings)
namespace esphome::fritzbox_aha {
namespace wifi {
struct WiFi {
 bool ap=false,roaming=false;int disabled=0,enabled=0;
 bool is_ap_active(){return ap;}bool is_roaming(){return roaming;}
 void disable(){++disabled;}void enable(){++enabled;}
};
WiFi hardware;WiFi *global_wifi_component=&hardware;
}
struct FritzboxAha {
 uint32_t health_checked_ms_=0;int web_mutex_=0;
 struct Firmware {bool installing=false,checking=false;} firmware_state_;
 struct Commands {bool active=false;bool running(){return active;}} command_buffer_;
 std::atomic<int> firmware_action_{0};
 bool wifi_scan_pending_=false,wifi_scan_running_=false;
 std::atomic<bool> backoff_protected_{false},http_active_{false},network_ready_{true};
 std::atomic<uint32_t> last_transport_ok_ms_{0},mqtt_last_rx_ms_{0},mqtt_last_ack_ms_{0},last_web_ok_ms_{0},
  transport_failures_{0},probe_failures_{0},recovery_count_{0};
 gateway::NetworkHealth health_;
 std::function<void()> pending;
 void set_timeout(const char*,uint32_t delay,std::function<void()> fn){assert(delay==500);pending=fn;}
 void network_health_tick_();
};
'''+method+r'''
using namespace esphome::fritzbox_aha;
int main(){
 FritzboxAha g;
 // A full day of regular healthy ticks has no periodic logging or reset.
 for(clock_ms=5000;clock_ms<=86400000;clock_ms+=5000){g.last_transport_ok_ms_=clock_ms;g.network_health_tick_();}
 assert(warnings==0 && wifi::hardware.disabled==0 && !g.pending);
 g.last_transport_ok_ms_=0;clock_ms+=5000;
 g.transport_failures_=3;g.probe_failures_=3;
 auto guarded_tick=[&](){clock_ms+=5000;g.network_health_tick_();assert(warnings==0 && wifi::hardware.disabled==0);};
 // Each individual OTA, configuration, HTTP, WiFi and locking guard must work.
 g.firmware_state_.installing=true;guarded_tick();g.firmware_state_.installing=false;
 g.firmware_state_.checking=true;guarded_tick();g.firmware_state_.checking=false;
 g.firmware_action_=1;guarded_tick();g.firmware_action_=0;
 g.wifi_scan_pending_=true;guarded_tick();g.wifi_scan_pending_=false;
 g.wifi_scan_running_=true;guarded_tick();g.wifi_scan_running_=false;
 g.command_buffer_.active=true;guarded_tick();g.command_buffer_.active=false;
 g.backoff_protected_=true;guarded_tick();g.backoff_protected_=false;
 g.http_active_=true;guarded_tick();g.http_active_=false;
 g.network_ready_=false;guarded_tick();g.network_ready_=true;
 wifi::hardware.ap=true;guarded_tick();wifi::hardware.ap=false;
 wifi::hardware.roaming=true;guarded_tick();wifi::hardware.roaming=false;
 mutex_available=false;guarded_tick();mutex_available=true;
 // Actual communications, from each path, suppress recovery despite old failures.
 for(auto *progress:{&g.last_transport_ok_ms_,&g.mqtt_last_rx_ms_,&g.mqtt_last_ack_ms_,&g.last_web_ok_ms_}){
  *progress=clock_ms;guarded_tick();*progress=0;
 }
 g.transport_failures_=2;guarded_tick();g.transport_failures_=3;
 g.probe_failures_=2;guarded_tick();g.probe_failures_=3;
 clock_ms+=5000;g.network_health_tick_();
 assert(warnings==1 && g.recovery_count_==1 && wifi::hardware.disabled==1 && !g.network_ready_);
 assert(g.pending && wifi::hardware.enabled==0);g.pending();g.pending=nullptr;
 assert(wifi::hardware.enabled==1);
 g.network_ready_=true;clock_ms+=5000;g.network_health_tick_();
 assert(warnings==1 && wifi::hardware.disabled==1); // cooldown
 clock_ms=g.health_.last_restart+900000;g.network_health_tick_();
 assert(warnings==2 && wifi::hardware.disabled==2);
 std::cout<<"PASS: operating loop stays silent when healthy; recovery guards, communications evidence, one warning and cooldown retained\n";
}
'''
with tempfile.TemporaryDirectory() as folder:
    p=Path(folder)
    (p/'health.cpp').write_text(harness)
    subprocess.run(['clang++','-std=c++17','-fsanitize=address,undefined','-I',str(component),
                    str(p/'health.cpp'),'-o',str(p/'health')],check=True)
    subprocess.run([str(p/'health')],check=True)
