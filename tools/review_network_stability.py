"""Offline evidence for the 0.1.19 stability review, not a hardware test.

Uses the exact checked-out publisher and installed ESP-IDF methods. The transport,
broker, clock and mutex holder are simulated. No network or device access.
Historical reproduction for a selected release. Current fixes are covered by
tools/test.sh (HTTP budget, MQTT owner contract and fair telemetry).
"""
from pathlib import Path
import argparse
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

def section(source, first, following):
    start = source.index(first)
    return source[start:source.index(following, start)]

parser = argparse.ArgumentParser()
parser.add_argument("--idf", type=Path, required=True, help="Exact ESP-IDF source tree used by the build")
parser.add_argument("--baseline",default="v0.1.19",help="Historical Git source to reproduce, default v0.1.19")
args = parser.parse_args()
http = (args.idf / "components/esp_http_client/esp_http_client.c").read_text()
mqtt = (args.idf / "components/mqtt/esp-mqtt/mqtt_client.c").read_text()
web = subprocess.check_output(["git","show",f"{args.baseline}:components/fritzbox_aha/gateway_web.cpp"],cwd=ROOT,text=True)
gateway = subprocess.check_output(["git","show",f"{args.baseline}:components/fritzbox_aha/fritzbox_aha.cpp"],cwd=ROOT,text=True)
# This ordering is the gap under test: open sends request headers before the timer starts.
method = section(gateway, "FritzboxAha::HttpResult FritzboxAha::http_(", "bool FritzboxAha::login_()")
assert method.index("esp_http_client_open(client") < method.index("deadline.start(")

http_prelude = r"""
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <iostream>
#define ESP_LOGE(...)
#define ESP_LOGD(...)
using esp_err_t=int;
constexpr int ESP_OK=0,ESP_FAIL=-1,ESP_ERR_HTTP_WRITE_DATA=-3,ESP_ERR_HTTP_CONNECTING=-6,ESP_ERR_HTTP_EAGAIN=-7;
constexpr int HTTP_STATE_REQ_COMPLETE_HEADER=4,HTTP_EVENT_HEADERS_SENT=5,HTTP_EVENT_ERROR=6;
struct Buffer { char data[1025]{}; };
struct Request { Buffer *buffer; int headers=0; };
struct Client { Request *request; bool first_line_prepared=true,is_async=false;
 int header_index=0,data_written_index=0,data_write_left=0,post_len=0,state=0;
 int buffer_size_tx=1024,timeout_ms=8000,transport=0; };
using esp_http_client_handle_t=Client*;
int elapsed=0, writes=0;
int http_client_prepare_first_line(Client*,int) {return 0;}
int esp_http_client_write(Client*,const char*,int) {assert(false);return -1;}
int http_header_generate_string(int,int index,char*,int *length) {if(index)return 0;*length=4;return 1;}
int esp_transport_write(int,const char*,int,int timeout) {assert(timeout==8000);elapsed+=7000;++writes;return 1;}
int esp_http_client_close(Client*) {return 0;}
static int esp_http_client_connect(Client*) {return 0;}
int esp_transport_get_error_handle(int) {return 0;}
template<class... T> void http_dispatch_event(T...) {}
template<class... T> void http_dispatch_event_to_event_loop(T...) {}
"""
http_methods = section(http, "esp_err_t esp_http_client_request_send(esp_http_client_handle_t client, int write_len)\n{", "static esp_err_t esp_http_client_send_post_data(") + section(http, "esp_err_t esp_http_client_open(esp_http_client_handle_t client, int write_len)\n{", "int esp_http_client_write(")
http_main = r"""
int main() {Buffer b;Request r{&b};Client c{&r};
 assert(esp_http_client_open(&c,0)==ESP_OK);assert(writes==4 && elapsed==28000);
 std::cout<<"CONFIRMED: SDK open/header-send takes 28000 simulated ms before the gateway deadline starts (4 x 7000 ms partial writes).\n";
}
"""

publish_prelude = r"""
#include "runtime_config.h"
#include "aha_protocol.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <iostream>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
using namespace esphome::fritzbox_aha;
#define ESP_LOGI(...)
#define ESP_LOGE(...)
constexpr unsigned portMAX_DELAY=UINT32_MAX;
std::recursive_mutex api_mutex;
#define MQTT_API_LOCK(c) api_mutex.lock()
#define MQTT_API_UNLOCK(c) api_mutex.unlock()
struct MqttConfig {int outbox_limit=0;};
struct Client {MqttConfig *config; int outbox=0;};
using esp_mqtt_client_handle_t=Client*;
int outbox_get_size(int) {return 0;}
std::deque<std::string> pending;
std::set<std::string> delivered;
int mqtt_client_enqueue_publish(Client*,const char *topic,const char*,int,int,int,bool) {
 if(pending.size()==3)return -1;
 pending.push_back(topic);return 1;
}
uint32_t now=1000;
uint32_t web_millis(){return now;}
int xSemaphoreTake(int,unsigned){return 1;}
void xSemaphoreGive(int){}
struct FritzboxAha {
 int web_mutex_=0;
 struct Snapshot {int device_count=2;bool authenticated=true,connected=true;} web_last_;
 uint32_t web_observation_at_=1000,web_revision_=1,mqtt_last_observation_=0;
 std::shared_ptr<gateway::Config> runtime_config_,mqtt_config_;
 std::vector<protocol::Thermostat> web_devices_;
 MqttConfig settings;Client client{&settings};Client *mqtt_client_=&client;
 void mqtt_publish_state_();
 FritzboxAha() {
  runtime_config_=mqtt_config_=std::make_shared<gateway::Config>();runtime_config_->revision=1;
  for(int i=0;i<2;++i){auto n=std::to_string(i);gateway::Device d;
   d.ain=n;d.actual_topic=n+"/actual";d.target_topic=n+"/target";d.battery_topic=n+"/battery";
   runtime_config_->devices.push_back(d);protocol::Thermostat t;t.ain=n;t.present="1";
   t.celsius="200";t.tsoll="40";t.battery="90";web_devices_.push_back(t);}
 }
};
"""
publish_methods = section(mqtt, "int esp_mqtt_client_enqueue(", "esp_err_t esp_mqtt_client_register_event(") + section(web, "void FritzboxAha::mqtt_publish_state_()", "bool FritzboxAha::mqtt_test_()")
publish_main = r"""
int main(){FritzboxAha g;
 // A slow broker frees only one slot between retries. All retries start at topic zero.
 for(int tick=0;tick<30;++tick){g.mqtt_publish_state_();
  if(!pending.empty()){delivered.insert(pending.front());pending.pop_front();}now+=1000;}
 assert(!delivered.count("1/battery"));assert(g.mqtt_last_observation_==0);
 std::cout<<"CONFIRMED: partial outbox retries starve later measurement topics for 30 rounds.\n";
 pending.clear();
 std::mutex handshake;std::condition_variable signal;bool locked=false;
 std::thread holder([&]{api_mutex.lock();{std::lock_guard<std::mutex> l(handshake);locked=true;}
  signal.notify_one();std::this_thread::sleep_for(std::chrono::milliseconds(200));api_mutex.unlock();});
 {std::unique_lock<std::mutex> l(handshake);signal.wait(l,[&]{return locked;});}
 auto start=std::chrono::steady_clock::now();g.mqtt_publish_state_();
 auto waited=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
 holder.join();assert(waited>=100);
 std::cout<<"CONFIRMED: production publisher blocks the caller on the SDK API mutex ("<<waited<<" ms in controlled simulation).\n";
}
"""
with tempfile.TemporaryDirectory() as folder:
    for name, source in [("open",http_prelude+http_methods+http_main), ("publisher",publish_prelude+publish_methods+publish_main)]:
        cpp=Path(folder)/(name+".cpp");binary=Path(folder)/name
        cpp.write_text(source)
        subprocess.run(["clang++","-std=c++17","-pthread","-fsanitize=address,undefined","-Wno-deprecated-declarations",
                        "-I",str(ROOT/"components/fritzbox_aha"),"-I",str(ROOT/"tests"),str(cpp),"-lexpat","-o",str(binary)],check=True)
        subprocess.run([str(binary)],check=True)
