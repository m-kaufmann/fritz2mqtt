#pragma once
#include "esphome/core/component.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include <atomic>

namespace esphome::network_path_probe {
class NetworkPathProbe : public Component, public AsyncWebHandler {
 public:
  void set_load_gateway_wifi(bool v) { load_wifi_=v; }
  void set_mirror_gateway_paths(bool v) { mirror_paths_=v; }
  void set_protocols(uint8_t v) { protocols_=v; }
  float get_setup_priority() const override { return setup_priority::WIFI+2.0f; }
  void setup() override;
  void loop() override;
  bool canHandle(AsyncWebServerRequest *r) const override;
  void handleRequest(AsyncWebServerRequest *r) override;
 private:
  bool load_wifi_=false,mirror_paths_=false;
  uint8_t protocols_=0;
  bool protocols_applied_=false;
  std::atomic<uint8_t> protocols_actual_{0};
  std::atomic<bool> tx_callback_{false};
  std::atomic<uint32_t> gap_{0};
  uint32_t at_=0,previous_=0,boot_=0;
  std::string snapshot_();
};
}
