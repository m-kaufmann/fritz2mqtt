#pragma once

#include <string>
#include <cmath>
#include <memory>
#include <atomic>
#include "mqtt_client.h"
#include "aha_protocol.h"
#include "runtime_config.h"
#include "command_buffer.h"
#include "mqtt_subscriptions.h"
#include "telemetry_buffer.h"
#include "network_health.h"
#include "http_request_body.h"
#include "firmware_policy.h"
#ifdef USE_FRITZ2MQTT_UPDATE
#include "esphome/components/http_request/update/http_request_update.h"
#endif
#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/component.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace esphome::fritzbox_aha {

class FritzboxAha : public PollingComponent, public AsyncWebHandler, public wifi::WiFiScanResultsListener {
 public:
#ifdef USE_FRITZ2MQTT_UPDATE
  void set_firmware_update(http_request::HttpRequestUpdate *v) { firmware_update_ = v; }
#endif
  void set_firmware_channel(const std::string &v) { firmware_channel_ = v; }
  void set_storage_namespace(const std::string &v) { storage_namespace_ = v; }
  void set_host(const std::string &v) { host_ = v; }
  void set_username(const std::string &v) { username_ = v; }
  void set_password(const std::string &v) { password_ = v; }
  void set_diagnostic(text_sensor::TextSensor *v) { diagnostic_ = v; }
  void set_authentication_method(text_sensor::TextSensor *v) { method_sensor_ = v; }
  void set_device_count(sensor::Sensor *v) { count_sensor_ = v; }
  void set_connected(binary_sensor::BinarySensor *v) { connected_sensor_ = v; }
  void set_authenticated(binary_sensor::BinarySensor *v) { authenticated_sensor_ = v; }
  void set_thermostat_ain(const std::string &v) { thermostat_ain_ = v; }
  void set_thermostat_name(text_sensor::TextSensor *v) { thermostat_name_ = v; }
  void set_thermostat_identifier(text_sensor::TextSensor *v) { thermostat_identifier_ = v; }
  void set_thermostat_model(text_sensor::TextSensor *v) { thermostat_model_ = v; }
  void set_thermostat_status(text_sensor::TextSensor *v) { thermostat_status_ = v; }
  void set_thermostat_mode(text_sensor::TextSensor *v) { thermostat_mode_ = v; }
  void set_thermostat_battery_status(text_sensor::TextSensor *v) { thermostat_battery_status_ = v; }
  void set_thermostat_temperature(sensor::Sensor *v) { thermostat_temperature_ = v; }
  void set_thermostat_target_temperature(sensor::Sensor *v) { thermostat_target_temperature_ = v; }
  void set_thermostat_battery(sensor::Sensor *v) { thermostat_battery_ = v; }
  void set_allow_temperature_control(bool v) { allow_control_ = v; }
  void set_thermostat_command_status(text_sensor::TextSensor *v) { command_status_ = v; }
  void request_target_temperature(float value);
  // Read only; call from the ESPHome main loop (e.g. an interval lambda).
  bool status_led_ready();
  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) override;
  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::WIFI + 1.0f; }

 private:
  std::string firmware_channel_ = "stable";
  firmware::Candidate firmware_state_;
  float firmware_progress_ = 0;
  std::atomic<int> firmware_action_{0};
  std::string firmware_message_ = "Updatefunktion in diesem Build nicht eingerichtet";
  std::string firmware_expected_;
  uint32_t firmware_check_started_ = 0;
#ifdef USE_FRITZ2MQTT_UPDATE
  http_request::HttpRequestUpdate *firmware_update_ = nullptr;
#endif
  void firmware_setup_();
  void firmware_tick_();
  void firmware_changed_();
  std::string firmware_json_();
  bool firmware_request_(bool install, const std::string &version, std::string &error);
  // The IDF HTTP server dispatches these callbacks serially on its HTTP task.
  gateway::HttpRequestBody request_body_;
  AsyncWebServerRequest *body_request_ = nullptr;
  struct Snapshot {
    char diagnostic[128] = "Start";
    char method[12] = "Unbekannt";
    bool connected = false;
    bool authenticated = false;
    int device_count = -1;
    char name[257] = "", ain[257] = "", product[257] = "";
    char thermostat_status[128] = "Keine aktuellen Daten";
    char mode[32] = "Unbekannt", battery_status[32] = "Unbekannt";
    float temperature = NAN, target = NAN, battery = NAN;
  };
  using Command = gateway::CommandBuffer::Command;
  gateway::CommandBuffer command_buffer_;
  struct CommandResult { char message[160] = ""; };
  bool allow_control_ = false;
  std::atomic<bool> command_busy_{false};
  SemaphoreHandle_t web_mutex_ = nullptr;
  std::shared_ptr<const gateway::Config> runtime_config_;
  uint32_t applied_revision_ = 0;
  Snapshot web_last_;
  // Numeric, secret-free HTTP evidence survives later successful requests until reboot.
  struct HttpObservation {
    const char *operation = "none", *phase = "none";
    uint32_t at_ms = 0, elapsed_ms = 0, bytes = 0, heap = 0;
    int status = 0, error = 0, socket_error = 0, last_read = 0, rssi = 0;
    int task_errno = 0, transport_error = 0, transport_detail = 0, channel = 0;
    char ap_bssid[18] = "";
    bool complete = false, wifi_connected = false;
  };
  HttpObservation web_http_last_, web_http_failure_;
  uint32_t web_http_requests_ = 0, web_http_failures_ = 0;
  uint32_t web_observation_at_ = 0, web_revision_ = 0;
  std::vector<protocol::Thermostat> discovered_, web_devices_;
  std::string web_command_ain_, web_command_message_ = "Bereit", active_command_ain_, csrf_token_;
  std::atomic<bool> network_recovered_{false};
  bool protected_backoff_ = false;
  std::atomic<bool> wifi_restart_requested_{false}, network_ready_{false};
  std::atomic<bool> wifi_events_registered_{false}, ip_events_registered_{false};
  std::atomic<uint32_t> last_loop_ms_{0}, max_loop_gap_ms_{0};
  std::atomic<uint32_t> wifi_connects_{0}, wifi_disconnects_{0}, last_disconnect_ms_{0},
      last_disconnect_reason_{0}, ip_acquired_{0}, ip_lost_{0}, ap_starts_{0}, ap_stops_{0};
  uint32_t network_registration_attempt_ms_ = 0;
  void network_tick_();
  void diagnostic_tick_();
  std::string diagnostics_json_(bool events = true);
  void network_probe_();
  void event_(uint16_t subsystem, uint16_t code, int32_t value = 0);
  struct DiagnosticEvent { uint32_t seq=0, at=0; uint16_t subsystem=0, code=0; int32_t value=0; };
  portMUX_TYPE event_mux_ = portMUX_INITIALIZER_UNLOCKED;
  DiagnosticEvent events_[64]{};
  uint32_t event_sequence_=0;
  std::atomic<uint32_t> worker_phase_{0}, worker_progress_ms_{0}, http_phase_{0}, http_started_ms_{0},
      retry_until_ms_{0}, transport_failures_{0}, last_transport_ok_ms_{0}, last_web_ok_ms_{0},
      probe_failures_{0}, probe_at_ms_{0}, probe_result_{0}, heap_after_http_{0};
  std::atomic<bool> recovery_requested_{false}, backoff_protected_{false};
  gateway::NetworkHealth health_;
  uint32_t boot_id_=0, diagnostic_at_ms_=0, serial_event_cursor_=0;
  std::atomic<uint32_t> recovery_count_{0};
  static void network_event_(void *arg, esp_event_base_t base, int32_t id, void *data);
  void wifi_loop_();
  struct WifiScanNetwork {
    std::string ssid;
    int8_t rssi;
    bool locked;
  };
  bool wifi_scan_pending_ = false, wifi_scan_running_ = false;
  const char *wifi_scan_error_ = nullptr;
  std::vector<WifiScanNetwork> wifi_scan_networks_;
  void wifi_scan_start_();
  void on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) override;
  void wifi_scan_finish_(std::vector<WifiScanNetwork> networks, const char *error);
  std::string wifi_scan_json_();
  struct MqttInput {
    char topic[161] = "", payload[33] = "";
    uint32_t revision = 0, created_at = 0, generation = 0;
    uint8_t rejected = 0;
    bool retained = false, duplicate = false;
  };
  esp_mqtt_client_handle_t mqtt_client_ = nullptr;
  QueueHandle_t mqtt_inputs_ = nullptr, mqtt_ack_queue_ = nullptr, mqtt_notices_ = nullptr, mqtt_rejects_ = nullptr;
  struct MqttNotice { char text[160]; };
  TaskHandle_t mqtt_worker_ = nullptr;
  gateway::TelemetryBuffer telemetry_;
  std::atomic<uint32_t> mqtt_last_rx_ms_{0}, mqtt_last_ack_ms_{0}, mqtt_last_progress_ms_{0}, mqtt_phase_{0},
      mqtt_outbox_bytes_{0}, mqtt_pending_metrics_{0}, mqtt_notice_drops_{0};
  static void mqtt_worker_entry_(void *arg);
  void mqtt_worker_run_();
  void mqtt_tick_();
  bool mqtt_setup_();
  struct MqttAck { int id; bool accepted; uint32_t generation; };
  gateway::Subscriptions subscriptions_;
  std::shared_ptr<const gateway::Config> mqtt_config_;
  std::string mqtt_client_id_, mqtt_status_text_ = "Start", mqtt_last_input_ = "Noch keine Nachricht";
  std::atomic<bool> mqtt_connected_{false}, mqtt_test_requested_{false};
  std::atomic<uint32_t> mqtt_generation_{0}, mqtt_active_revision_{0}, mqtt_rx_{0}, mqtt_ignored_{0},
      mqtt_rejected_{0}, mqtt_accepted_{0}, mqtt_acks_{0}, mqtt_subacks_{0};
  uint32_t mqtt_last_observation_ = 0, mqtt_next_check_ = 0;
  std::atomic<uint32_t> mqtt_seen_generation_{0}, mqtt_subscriptions_{0};
  void mqtt_loop_();
  void mqtt_publish_state_();
  void mqtt_message_(const char *message);
  bool mqtt_test_();
  static void mqtt_event_(void *arg, esp_event_base_t base, int32_t id, void *data);
  void init_web_();
  void apply_runtime_config_();
  std::shared_ptr<const gateway::Config> config_copy_();
  bool queue_temperature_(const std::string &ain, float target, std::string &error, uint32_t expected_revision = UINT32_MAX, bool outlet = false, uint32_t received_at = UINT32_MAX);
  std::string status_json_();
  std::string config_json_(const gateway::Config &config, bool secrets);
  bool decode_config_(const std::string &body, const gateway::Config &previous, gateway::Config &out, std::string &error);
  bool save_config_(const gateway::Config &config);
  void serve_json_(AsyncWebServerRequest *request, int code, const std::string &body);
  uint32_t observation_at_ = 0;
  QueueHandle_t command_results_ = nullptr;
  text_sensor::TextSensor *command_status_ = nullptr;
  void execute_command_(const Command &command);
  void command_result_(const std::string &message, const char *state = "finished");
  struct HttpResult {
    bool complete = false;
    int status = 0;
    int error = 0;
    const char *stage = "init";
    std::string body;
  };
  std::string storage_namespace_ = "fritz2mqtt";
  std::string host_, username_, password_, thermostat_ain_;
  Snapshot thermostat_;
  text_sensor::TextSensor *thermostat_name_ = nullptr;
  text_sensor::TextSensor *thermostat_identifier_ = nullptr;
  text_sensor::TextSensor *thermostat_model_ = nullptr;
  text_sensor::TextSensor *thermostat_status_ = nullptr;
  text_sensor::TextSensor *thermostat_mode_ = nullptr;
  text_sensor::TextSensor *thermostat_battery_status_ = nullptr;
  sensor::Sensor *thermostat_temperature_ = nullptr;
  sensor::Sensor *thermostat_target_temperature_ = nullptr;
  sensor::Sensor *thermostat_battery_ = nullptr;

  // Session material belongs exclusively to the worker; never exposed as an entity.
  std::string sid_, method_ = "Unbekannt";
  uint32_t retry_at_ = 0;
  uint8_t failures_ = 0;
  QueueHandle_t results_ = nullptr;
  SemaphoreHandle_t requests_ = nullptr;
  TaskHandle_t worker_ = nullptr;
  text_sensor::TextSensor *diagnostic_ = nullptr, *method_sensor_ = nullptr;
  sensor::Sensor *count_sensor_ = nullptr;
  binary_sensor::BinarySensor *connected_sensor_ = nullptr, *authenticated_sensor_ = nullptr;
  Snapshot last_;
  bool have_last_ = false;

  static void worker_entry_(void *arg);
  void worker_run_();
  void cycle_();
  bool login_();
  bool discover_devices_();
  bool refresh_session_();
  HttpResult http_(const std::string &path, const std::string &post = "");
  void report_(const std::string &message, bool connected, bool authenticated, int count = -1);
  void backoff_(uint32_t minimum_seconds = 0);
  static void crypto_yield_() { vTaskDelay(1); }
};

}  // namespace esphome::fritzbox_aha
