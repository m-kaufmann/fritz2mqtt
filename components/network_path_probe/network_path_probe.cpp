#include "network_path_probe.h"
#include "packet_fields.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/components/json/json_util.h"
#include "esphome/core/log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_private/wifi.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "netif/ethernet.h"
#include "nvs.h"
#include <atomic>
#include <cstdio>

namespace esphome::network_path_probe {
static std::atomic<uint32_t> own_ip{0};
struct Counts { std::atomic<uint32_t> all{0},ip{0},arp{0},echo{0},reply{0},syn{0},synack{0},conflict{0}; };
static Counts driver,stack,transmit;
static std::atomic<uint32_t> tx_errors{0},tx_last_error{0},rx_errors{0},tx_done_ok{0},tx_done_bad{0};
static void count(Counts &c,const uint8_t *p,size_t n,bool incoming=false) {
  ++c.all;const uint32_t f=classify(p,n,own_ip.load());
  if(f&IP)++c.ip;if(f&ARP)++c.arp;if(f&ECHO)++c.echo;if(f&REPLY)++c.reply;
  if(f&SYN)++c.syn;if(f&SYNACK)++c.synack;if(incoming && f&CONFLICT)++c.conflict;
}
static void tx_done(uint8_t ifidx,uint8_t *,uint16_t *,bool ok) {
  if(ifidx==WIFI_IF_STA) {
    if(ok)++tx_done_ok;else ++tx_done_bad;
  }
}
void NetworkPathProbe::setup() {
  boot_=esp_random();
  if(load_wifi_) {
    nvs_handle_t h;size_t size=0;
    if(nvs_open("fritz2mqtt",NVS_READONLY,&h)!=ESP_OK) {mark_failed();return;}
    const bool valid=nvs_get_blob(h,"config_v1",nullptr,&size)==ESP_OK && size>0 && size<=65536;
    std::string body(valid?size:0,'\0');
    const bool read=valid && nvs_get_blob(h,"config_v1",body.data(),&size)==ESP_OK;
    nvs_close(h);
    if(!read) {mark_failed();return;}
    JsonDocument doc;
    if(deserializeJson(doc,body) || !doc["wifi"].is<JsonArray>()) {mark_failed();return;}
    auto *w=wifi::global_wifi_component;
    w->clear_sta();w->init_sta(2);
    size_t profiles=0;
    for(JsonObject row:doc["wifi"].as<JsonArray>()) {
      const std::string ssid=row["ssid"]|"";if(ssid.empty())continue;
      wifi::WiFiAP ap;ap.set_ssid(ssid);ap.set_password(row["password"]|"");w->add_sta(ap);++profiles;
      if(profiles==2)break;
    }
    if(!profiles) {mark_failed();return;}
  }
  web_server_base::global_web_server_base->add_handler(this);
}
std::string NetworkPathProbe::snapshot_() {
  wifi_ap_record_t ap{};const bool associated=esp_wifi_sta_get_ap_info(&ap)==ESP_OK;
  char out[1200];
  std::snprintf(out,sizeof(out),
    "{\"probe\":1,\"boot\":%u,\"uptime_ms\":%llu,\"heap\":%u,\"gap\":%u,\"wifi\":%d,\"rssi\":%d,"
    "\"driver_all\":%u,\"driver_ip\":%u,\"driver_arp\":%u,\"driver_echo\":%u,\"driver_syn\":%u,\"conflicts\":%u,"
    "\"stack_all\":%u,\"stack_ip\":%u,\"stack_arp\":%u,\"stack_echo\":%u,\"stack_syn\":%u,"
    "\"tx_all\":%u,\"tx_reply\":%u,\"tx_synack\":%u,\"tx_errors\":%u,\"tx_last_error\":%u,\"rx_errors\":%u,"
    "\"tx_done_ok\":%u,\"tx_done_bad\":%u,\"protocols\":%u,\"ip_ready\":%s,\"tx_callback\":%s}",
    unsigned(boot_),static_cast<unsigned long long>(esp_timer_get_time()/1000),unsigned(esp_get_free_heap_size()),unsigned(gap_),associated,associated?ap.rssi:0,
    unsigned(driver.all),unsigned(driver.ip),unsigned(driver.arp),unsigned(driver.echo),unsigned(driver.syn),unsigned(driver.conflict),
    unsigned(stack.all),unsigned(stack.ip),unsigned(stack.arp),unsigned(stack.echo),unsigned(stack.syn),
    unsigned(transmit.all),unsigned(transmit.reply),unsigned(transmit.synack),unsigned(tx_errors),unsigned(tx_last_error),unsigned(rx_errors),
    unsigned(tx_done_ok),unsigned(tx_done_bad),unsigned(protocols_actual_.load()),own_ip.load()?"true":"false",tx_callback_?"true":"false");
  return out;
}
void NetworkPathProbe::loop() {
  const uint32_t now=esp_timer_get_time()/1000;
  if(protocols_ && !protocols_applied_ && esp_wifi_set_protocol(WIFI_IF_STA,protocols_)==ESP_OK) {
    protocols_applied_=true;ESP_LOGI("path_test","Client protocol mask set to %u",unsigned(protocols_));
  }
  if(previous_ && now-previous_>gap_)gap_=now-previous_;previous_=now;
  if(now-at_<5000)return;at_=now;
  auto *n=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");esp_netif_ip_info_t ip{};
  if(n && esp_netif_get_ip_info(n,&ip)==ESP_OK)own_ip=ip.ip.addr;
  uint8_t protocol=0;if(esp_wifi_get_protocol(WIFI_IF_STA,&protocol)==ESP_OK)protocols_actual_=protocol;
  if(!tx_callback_ && esp_wifi_set_tx_done_cb(tx_done)==ESP_OK)tx_callback_=true;
  ESP_LOGI("path_diag","%s",snapshot_().c_str());
}
bool NetworkPathProbe::canHandle(AsyncWebServerRequest *r) const {
  char buffer[AsyncWebServerRequest::URL_BUF_SIZE];const auto url=r->url_to(buffer);
  return r->method()==HTTP_GET && (url=="/gateway/api/packet-path" ||
    (mirror_paths_ && (url=="/gateway/api/diagnostics" || url=="/gateway/api/status" || url=="/gateway/api/firmware")));
}
void NetworkPathProbe::handleRequest(AsyncWebServerRequest *r) {
  auto *response=r->beginResponse(200,"application/json",snapshot_());
  response->addHeader("Cache-Control","no-store");r->send(response);
}
}

// GNU ld wraps SDK boundaries without changing packet ownership or IO results.
extern "C" {
esp_err_t __real_esp_netif_receive(esp_netif_t *,void *,size_t,void *);
esp_err_t __wrap_esp_netif_receive(esp_netif_t *n,void *p,size_t len,void *eb) {
  using namespace esphome::network_path_probe;count(driver,static_cast<uint8_t *>(p),len,true);
  const auto result=__real_esp_netif_receive(n,p,len,eb);if(result!=ESP_OK)++rx_errors;return result;
}
err_t __real_ethernet_input(pbuf *,netif *);
err_t __wrap_ethernet_input(pbuf *p,netif *n) {
  uint8_t header[74];const size_t len=pbuf_copy_partial(p,header,sizeof(header),0);
  esphome::network_path_probe::count(esphome::network_path_probe::stack,header,len);
  return __real_ethernet_input(p,n);
}
esp_err_t __real_esp_netif_transmit(esp_netif_t *,void *,size_t);
esp_err_t __wrap_esp_netif_transmit(esp_netif_t *n,void *p,size_t len) {
  using namespace esphome::network_path_probe;count(transmit,static_cast<uint8_t *>(p),len);
  auto r=__real_esp_netif_transmit(n,p,len);if(r!=ESP_OK){++tx_errors;tx_last_error=r;}return r;
}
esp_err_t __real_esp_netif_transmit_wrap(esp_netif_t *,void *,size_t,void *);
esp_err_t __wrap_esp_netif_transmit_wrap(esp_netif_t *n,void *p,size_t len,void *b) {
  using namespace esphome::network_path_probe;count(transmit,static_cast<uint8_t *>(p),len);
  auto r=__real_esp_netif_transmit_wrap(n,p,len,b);if(r!=ESP_OK){++tx_errors;tx_last_error=r;}return r;
}
}
