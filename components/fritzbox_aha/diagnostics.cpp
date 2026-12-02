#include "fritzbox_aha.h"
#include "gateway_json.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esphome/core/log.h"
#include <algorithm>
#include <cstdio>
#include <fcntl.h>
#include <cerrno>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>

namespace esphome::fritzbox_aha {
static uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time()/1000); }
void FritzboxAha::event_(uint16_t subsystem,uint16_t code,int32_t value) {
  portENTER_CRITICAL(&event_mux_);
  const uint32_t seq=++event_sequence_;
  events_[(seq-1)%64]={seq,now_ms(),subsystem,code,value};
  portEXIT_CRITICAL(&event_mux_);
}
void FritzboxAha::network_probe_() {
  const uint32_t now=now_ms();
  if (!network_ready_ || transport_failures_<3 || (probe_at_ms_ && uint32_t(now-probe_at_ms_)<60000)) return;
  probe_at_ms_=now;
  esp_netif_ip_info_t info{};
  auto *netif=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (!netif || esp_netif_get_ip_info(netif,&info)!=ESP_OK || !info.gw.addr) { probe_result_=3; return; }
  worker_phase_=4; worker_progress_ms_=now;
  const int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  bool success=false;
  if (fd>=0) {
    fcntl(fd,F_SETFL,fcntl(fd,F_GETFL,0)|O_NONBLOCK);
    sockaddr_in peer{};peer.sin_family=AF_INET;peer.sin_port=htons(80);peer.sin_addr.s_addr=info.gw.addr;
    int result=connect(fd,reinterpret_cast<sockaddr *>(&peer),sizeof(peer));
    if (result==0) success=true;
    else if(errno==EINPROGRESS) {
      fd_set set;FD_ZERO(&set);FD_SET(fd,&set);timeval timeout{0,500000};
      if(select(fd+1,nullptr,&set,nullptr,&timeout)>0) {
        int error=0;socklen_t length=sizeof(error);
        success=getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&length)==0 && error==0;
      }
    }
    close(fd);
  }
  probe_result_=success?1:2;
  if(success) { probe_failures_=0;last_transport_ok_ms_=now_ms(); }
  else ++probe_failures_;
  event_(4,success?1:2,probe_failures_);
}
std::string FritzboxAha::diagnostics_json_(bool include_events) {
  DiagnosticEvent copy[64]{};uint32_t sequence=0;
  if(include_events) {
    portENTER_CRITICAL(&event_mux_);sequence=event_sequence_;std::copy(std::begin(events_),std::end(events_),copy);portEXIT_CRITICAL(&event_mux_);
  }
  wifi_ap_record_t ap{};const bool associated=esp_wifi_sta_get_ap_info(&ap)==ESP_OK;
  wifi_ps_type_t ps=WIFI_PS_NONE;esp_wifi_get_ps(&ps);
  return gateway::build_json([&](JsonObject r) {
    r["schema"]=1;r["boot"]=boot_id_;r["uptime_ms"]=uint64_t(esp_timer_get_time()/1000);
    r["reset_reason"]=int(esp_reset_reason());
    r["heap_free"]=esp_get_free_heap_size();r["heap_min"]=esp_get_minimum_free_heap_size();
    r["heap_largest"]=heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);r["heap_after_http"]=heap_after_http_.load();
    r["main_age_ms"]=uint32_t(now_ms()-last_loop_ms_.load());r["main_max_gap_ms"]=max_loop_gap_ms_.load();
    r["aha_phase"]=worker_phase_.load();r["aha_progress_ms"]=worker_progress_ms_.load();
    r["http_phase"]=http_phase_.load();r["http_started_ms"]=http_started_ms_.load();
    const uint32_t retry=retry_until_ms_;r["backoff_ms"]=retry && int32_t(retry-now_ms())>0?retry-now_ms():0;
    r["backoff_protected"]=backoff_protected_.load();
    r["aha_stack_free"]=worker_?uxTaskGetStackHighWaterMark(worker_):0;
    r["mqtt_stack_free"]=mqtt_worker_?uxTaskGetStackHighWaterMark(mqtt_worker_):0;
    r["mqtt_phase"]=mqtt_phase_.load();r["mqtt_progress_ms"]=mqtt_last_progress_ms_.load();
    r["mqtt_rx_ms"]=mqtt_last_rx_ms_.load();r["mqtt_ack_ms"]=mqtt_last_ack_ms_.load();
    r["mqtt_generation"]=mqtt_generation_.load();r["mqtt_outbox_bytes"]=mqtt_outbox_bytes_.load();
    r["mqtt_pending_metrics"]=mqtt_pending_metrics_.load();r["diagnostic_drops"]=mqtt_notice_drops_.load();
    r["wifi_associated"]=associated;r["wifi_ready"]=network_ready_.load();r["wifi_power_save"]=int(ps);
    r["rssi"]=associated?ap.rssi:0;r["channel"]=associated?ap.primary:0;
    r["transport_failures"]=transport_failures_.load();r["transport_ok_ms"]=last_transport_ok_ms_.load();
    r["web_request_ms"]=last_web_ok_ms_.load();r["probe_failures"]=probe_failures_.load();
    r["probe_ms"]=probe_at_ms_.load();r["probe_result"]=probe_result_.load();r["recoveries"]=recovery_count_.load();
    if(include_events) {
      r["event_sequence"]=sequence;
      auto rows=r["events"].to<JsonArray>();
      const uint32_t count=std::min<uint32_t>(sequence,64);
      for(uint32_t n=sequence-count;n<sequence;++n) {const auto &e=copy[n%64];auto row=rows.add<JsonObject>();
        row["seq"]=e.seq;row["ms"]=e.at;row["subsystem"]=e.subsystem;row["code"]=e.code;row["value"]=e.value;
      }
    }
  });
}
void FritzboxAha::diagnostic_tick_() {
  const uint32_t now=now_ms();
  if(now-diagnostic_at_ms_<5000) return;
  diagnostic_at_ms_=now;
  bool guarded=true;
  if(xSemaphoreTake(web_mutex_,0)==pdTRUE) {
    guarded=firmware_state_.installing || firmware_state_.checking || firmware_action_.load()!=0 ||
      wifi_scan_pending_ || wifi_scan_running_ || command_buffer_.running() || backoff_protected_ || http_phase_;
    xSemaphoreGive(web_mutex_);
  }
  auto *wifi=wifi::global_wifi_component;
  guarded=guarded || !network_ready_ || wifi->is_ap_active() || wifi->is_roaming();
  uint32_t healthy=last_transport_ok_ms_;
  // Compare ages rather than timestamp order, including millis() wrap.
  for(uint32_t value:{mqtt_last_rx_ms_.load(),mqtt_last_ack_ms_.load(),last_web_ok_ms_.load()})
    if(uint32_t(now-value)<uint32_t(now-healthy)) healthy=value;
  if(health_.due(now,healthy,transport_failures_,probe_failures_,guarded)) {
    health_.restarted(now);recovery_count_=health_.restarts;event_(4,3,recovery_count_);
    network_ready_=false;
    wifi->disable();
    set_timeout("network_recovery",500,[wifi](){wifi->enable();});
  }
  wifi_ap_record_t ap{};const bool associated=esp_wifi_sta_get_ap_info(&ap)==ESP_OK;
  char line[512];
  std::snprintf(line,sizeof(line),"{\"boot\":%u,\"ms\":%u,\"heap\":%u,\"min\":%u,\"largest\":%u,\"loop\":%u,\"gap\":%u,\"aha\":%u,\"aha_ms\":%u,\"http\":%u,\"mqtt\":%u,\"mqtt_ms\":%u,\"rx\":%u,\"ack\":%u,\"pending\":%u,\"outbox\":%u,\"wifi\":%d,\"rssi\":%d,\"failures\":%u,\"probe\":%u,\"recoveries\":%u}",
      unsigned(boot_id_),unsigned(now),unsigned(esp_get_free_heap_size()),unsigned(esp_get_minimum_free_heap_size()),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),
      unsigned(now-last_loop_ms_),unsigned(max_loop_gap_ms_),unsigned(worker_phase_),unsigned(worker_progress_ms_),unsigned(http_phase_),unsigned(mqtt_phase_),unsigned(mqtt_last_progress_ms_),
      unsigned(mqtt_last_rx_ms_),unsigned(mqtt_last_ack_ms_),unsigned(mqtt_pending_metrics_),unsigned(mqtt_outbox_bytes_),associated,associated?ap.rssi:0,unsigned(transport_failures_),unsigned(probe_result_),unsigned(recovery_count_));
  ESP_LOGI("gateway_diag","%s",line);
  // Bounded serial drain: callbacks only write the ring; never log under its lock.
  DiagnosticEvent rows[3]{};uint32_t count=0,lost=0;
  portENTER_CRITICAL(&event_mux_);
  if(uint32_t(event_sequence_-serial_event_cursor_)>64) {
    lost=event_sequence_-serial_event_cursor_-64;serial_event_cursor_=event_sequence_-64;
  }
  while(serial_event_cursor_!=event_sequence_ && count<3) rows[count++]=events_[serial_event_cursor_++%64];
  portEXIT_CRITICAL(&event_mux_);
  if(lost) ESP_LOGW("gateway_event","lost=%u",unsigned(lost));
  for(uint32_t i=0;i<count;++i) ESP_LOGI("gateway_event","boot=%u seq=%u ms=%u subsystem=%u code=%u value=%d",
      unsigned(boot_id_),unsigned(rows[i].seq),unsigned(rows[i].at),unsigned(rows[i].subsystem),unsigned(rows[i].code),int(rows[i].value));
}
}
