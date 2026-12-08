#include "fritzbox_aha.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esphome/core/log.h"
#include <fcntl.h>
#include <cerrno>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>

namespace esphome::fritzbox_aha {
static uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time()/1000); }
void FritzboxAha::network_probe_() {
  const uint32_t now=now_ms();
  if (!network_ready_ || transport_failures_<3 || (probe_at_ms_ && uint32_t(now-probe_at_ms_)<60000)) return;
  probe_at_ms_=now;
  esp_netif_ip_info_t info{};
  auto *netif=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (!netif || esp_netif_get_ip_info(netif,&info)!=ESP_OK || !info.gw.addr) { probe_result_=3; return; }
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
}

void FritzboxAha::network_health_tick_() {
  const uint32_t now=now_ms();
  if(now-health_checked_ms_<5000) return;
  health_checked_ms_=now;
  bool guarded=true;
  if(xSemaphoreTake(web_mutex_,0)==pdTRUE) {
    guarded=firmware_state_.installing || firmware_state_.checking || firmware_action_.load()!=0 ||
      wifi_scan_pending_ || wifi_scan_running_ || command_buffer_.running() || backoff_protected_ || http_active_;
    xSemaphoreGive(web_mutex_);
  }
  auto *wifi=wifi::global_wifi_component;
  guarded=guarded || !network_ready_ || wifi->is_ap_active() || wifi->is_roaming();
  uint32_t healthy=last_transport_ok_ms_;
  // Compare ages rather than timestamp order, including millis() wrap.
  for(uint32_t value:{mqtt_last_rx_ms_.load(),mqtt_last_ack_ms_.load(),last_web_ok_ms_.load()})
    if(uint32_t(now-value)<uint32_t(now-healthy)) healthy=value;
  if(health_.due(now,healthy,transport_failures_,probe_failures_,guarded)) {
    health_.restarted(now);recovery_count_=health_.restarts;
    ESP_LOGW("fritzbox_aha", "WLAN-Wiederherstellung nach anhaltendem Transportausfall (Anzahl %u)", unsigned(recovery_count_));
    network_ready_=false;
    wifi->disable();
    set_timeout("network_recovery",500,[wifi](){wifi->enable();});
  }
}
}
