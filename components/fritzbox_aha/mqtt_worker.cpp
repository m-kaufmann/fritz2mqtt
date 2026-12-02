#include "fritzbox_aha.h"
#include "esp_crt_bundle.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include <cstdio>
#include <cstring>
#include <ctime>
namespace esphome::fritzbox_aha {
static uint32_t web_millis() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

bool FritzboxAha::mqtt_setup_() {
  mqtt_inputs_ = xQueueCreate(32, sizeof(MqttInput));
  mqtt_ack_queue_ = xQueueCreate(16, sizeof(MqttAck));
  mqtt_notices_ = xQueueCreate(1, sizeof(MqttNotice));
  mqtt_rejects_ = xQueueCreate(8, sizeof(MqttInput));
  return mqtt_inputs_ && mqtt_ack_queue_ && mqtt_notices_ && mqtt_rejects_ &&
      xTaskCreate(mqtt_worker_entry_, "gateway_mqtt", 8192, this, 1, &mqtt_worker_) == pdPASS;
}
void FritzboxAha::mqtt_worker_entry_(void *arg) { static_cast<FritzboxAha *>(arg)->mqtt_worker_run_(); }
void FritzboxAha::mqtt_worker_run_() {
  while (true) {
    mqtt_phase_ = 1;
    mqtt_tick_();
    mqtt_last_progress_ms_ = web_millis(); mqtt_phase_ = 0;
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void FritzboxAha::mqtt_message_(const char *message) {
  MqttNotice notice{};
  std::snprintf(notice.text, sizeof(notice.text), "%s", message);
  if (mqtt_notices_) xQueueOverwrite(mqtt_notices_, &notice);
}

void FritzboxAha::mqtt_event_(void *arg, esp_event_base_t, int32_t id, void *data) {
  auto *self = static_cast<FritzboxAha *>(arg);
  auto *e = static_cast<esp_mqtt_event_t *>(data);
  if (id == MQTT_EVENT_CONNECTED || id == MQTT_EVENT_DISCONNECTED || id == MQTT_EVENT_ERROR) self->event_(5,id);
  switch (id) {
    case MQTT_EVENT_BEFORE_CONNECT: self->mqtt_message_("Verbindung wird aufgebaut"); break;
    case MQTT_EVENT_CONNECTED:
      self->mqtt_last_rx_ms_ = web_millis();
      self->mqtt_connected_ = true;
      self->mqtt_generation_++;
      self->mqtt_message_("Verbunden");
      break;
    case MQTT_EVENT_DISCONNECTED:
      if (self->mqtt_connected_.exchange(false)) self->mqtt_message_("Verbindung unterbrochen; erneuter Versuch automatisch");
      self->mqtt_subacks_ = 0;
      break;
    case MQTT_EVENT_SUBSCRIBED: {
      bool accepted = e->data_len > 0 && e->data;
      for (int i = 0; accepted && i < e->data_len; ++i)
        accepted = static_cast<uint8_t>(e->data[i]) < 0x80;
      MqttAck ack{e->msg_id, accepted, self->mqtt_generation_.load()};
      if (self->mqtt_ack_queue_) xQueueSend(self->mqtt_ack_queue_, &ack, 0);
      break;
    }
    case MQTT_EVENT_PUBLISHED: self->mqtt_acks_++; self->mqtt_last_ack_ms_ = web_millis(); break;
    case MQTT_EVENT_ERROR:
      self->mqtt_message_(e->error_handle && e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED ?
          "Broker lehnt Anmeldung ab; Zugang und Berechtigung pruefen" : "Netzwerk/TLS-Fehler; Broker und Port pruefen");
      break;
    case MQTT_EVENT_DATA: {
      self->mqtt_rx_++; self->mqtt_last_rx_ms_ = web_millis();
      auto reject_input = [&](const char *reason, bool overflow = false) {
        self->mqtt_rejected_++;
        if (!e->topic || e->topic_len < 1 || e->topic_len > 160 ||
            std::memchr(e->topic, '\0', e->topic_len)) return;
        MqttInput rejected;
        std::memcpy(rejected.topic, e->topic, e->topic_len);
        rejected.rejected = overflow ? 2 : 1;
        rejected.created_at = web_millis();
        rejected.revision = self->mqtt_active_revision_.load();
        rejected.generation = self->mqtt_generation_.load();
        if (!self->mqtt_rejects_ || xQueueSend(self->mqtt_rejects_, &rejected, 0) != pdTRUE) ++self->mqtt_notice_drops_;
      };
      if (!self->mqtt_inputs_ || !e->data || !e->topic || e->current_data_offset != 0 || e->total_data_len != e->data_len ||
          e->data_len < 1 || e->data_len > 32 || e->topic_len < 1 || e->topic_len > 160 ||
          std::memchr(e->data, '\0', e->data_len) || std::memchr(e->topic, '\0', e->topic_len)) {
        reject_input("MQTT-Nachricht unvollstaendig oder ungueltig"); break;
      }
      MqttInput input;
      std::memcpy(input.topic, e->topic, e->topic_len);
      std::memcpy(input.payload, e->data, e->data_len);
      input.retained = e->retain; input.duplicate = e->dup;
      input.revision = self->mqtt_active_revision_.load(); input.created_at = web_millis();
      input.generation = self->mqtt_generation_.load();
      if (xQueueSend(self->mqtt_inputs_, &input, 0) != pdTRUE)
        reject_input("MQTT-Empfangspuffer voll", true);
      break;
    }
    default: break;
  }
}

void FritzboxAha::mqtt_loop_() {
  MqttNotice notice;
  if (mqtt_notices_ && xQueueReceive(mqtt_notices_, &notice, 0) == pdTRUE) {
    xSemaphoreTake(web_mutex_, portMAX_DELAY);
    mqtt_status_text_ = notice.text;
    xSemaphoreGive(web_mutex_);
  }
  MqttInput rejected;
  if (mqtt_rejects_ && xQueueReceive(mqtt_rejects_, &rejected, 0) == pdTRUE) {
    xSemaphoreTake(web_mutex_, portMAX_DELAY);
    const auto *device = gateway::command_device(*runtime_config_, rejected.topic, false);
    if (device && rejected.revision == runtime_config_->revision && rejected.generation == mqtt_generation_) command_buffer_.reject(device->ain, rejected.rejected == 2 ?
        "MQTT-Empfangspuffer voll" : "MQTT-Nachricht unvollstaendig oder ungueltig", web_millis(), rejected.rejected == 2);
    xSemaphoreGive(web_mutex_);
  }
  auto c = config_copy_();
  MqttInput input;
  if (xQueueReceive(mqtt_inputs_, &input, 0) == pdTRUE) {
    std::string result;
    float target = NAN;
    const auto *device = gateway::command_device(*c, input.topic);
    const auto *diagnostic_device = gateway::command_device(*c, input.topic, false);
    const auto parsed = device && device->outlet ? gateway::parse_switch_payload(input.payload, target) :
        gateway::parse_target_payload(input.payload, target);
    if (input.retained || input.duplicate || input.revision != c->revision || input.generation != mqtt_generation_.load() ||
        web_millis() - input.created_at > 10000 || !mqtt_connected_ || !device) {
      mqtt_rejected_++; result = "Nicht gesendet: gespeicherte/doppelte/veraltete Nachricht oder keine Freigabe";
    } else if (parsed == gateway::TargetPayload::IGNORE) {
      mqtt_ignored_++; result = "Kein Stellauftrag (9.9); nichts an FRITZ!Box gesendet";
      xSemaphoreTake(web_mutex_, portMAX_DELAY);
      command_buffer_.ignore(device->ain, web_millis());
      xSemaphoreGive(web_mutex_);
    } else if (parsed == gateway::TargetPayload::INVALID) {
      mqtt_rejected_++; result = "Nicht gesendet: ungueltiger MQTT-Sollwert";
    } else {
      std::string error;
      if (queue_temperature_(device->ain, target, error, input.revision, device->outlet, input.created_at)) {
        mqtt_accepted_++; result = "MQTT-Auftrag angenommen; FRITZ!Box-Rueckmeldung wird geprueft";
      } else { mqtt_rejected_++; result = error; }
    }
    xSemaphoreTake(web_mutex_, portMAX_DELAY);
    if (diagnostic_device && (!device || input.retained || input.duplicate || input.revision != c->revision || input.generation != mqtt_generation_.load() ||
        web_millis() - input.created_at > 10000 || !mqtt_connected_ ||
        parsed == gateway::TargetPayload::INVALID))
      command_buffer_.reject(diagnostic_device->ain, result, web_millis());
    mqtt_last_input_ = result;
    xSemaphoreGive(web_mutex_);
  }
  // Main loop never calls an SDK MQTT API or waits for the MQTT owner's lock.
}

void FritzboxAha::mqtt_tick_() {
  auto c = config_copy_();
  if (mqtt_test_requested_.exchange(false)) mqtt_test_();
  uint32_t now = web_millis();
  if (mqtt_next_check_ && static_cast<int32_t>(now - mqtt_next_check_) < 0) return;
  mqtt_next_check_ = now + 1000;
  if (!mqtt_config_ || c->revision != mqtt_config_->revision) {
    if (mqtt_client_) {
      mqtt_connected_ = false;
      esp_mqtt_client_stop(mqtt_client_);
      esp_mqtt_client_destroy(mqtt_client_);
      mqtt_client_ = nullptr;
    }
    mqtt_config_ = c; mqtt_active_revision_ = c->revision;
    mqtt_seen_generation_ = mqtt_generation_.load(); mqtt_last_observation_ = 0; telemetry_.clear();
    mqtt_subscriptions_ = 0; mqtt_subacks_ = 0; subscriptions_.reset();
  }
  if (c->mqtt_host.empty()) { mqtt_message_("Nicht eingerichtet"); return; }
  if (!network_ready_.load()) { mqtt_message_("Warte auf WLAN"); return; }
  if (!mqtt_client_) {
    if (c->mqtt_tls && std::time(nullptr) < 1700000000) {
      if (!esp_sntp_enabled()) {
        esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
        static char ntp_server[] = "pool.ntp.org";
        esp_sntp_setservername(0, ntp_server);
        esp_sntp_init();
      }
      mqtt_message_("TLS: Warte auf NTP-Uhrzeit"); return;
    }
    mqtt_client_id_ = "fritz2mqtt-" + get_mac_address();
    esp_mqtt_client_config_t cfg{};
    cfg.broker.address.hostname = mqtt_config_->mqtt_host.c_str();
    cfg.broker.address.port = mqtt_config_->mqtt_port;
    cfg.broker.address.transport = c->mqtt_tls ? MQTT_TRANSPORT_OVER_SSL : MQTT_TRANSPORT_OVER_TCP;
    if (c->mqtt_tls) cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.credentials.client_id = mqtt_client_id_.c_str();
    if (!c->mqtt_username.empty()) cfg.credentials.username = mqtt_config_->mqtt_username.c_str();
    if (!c->mqtt_password.empty()) cfg.credentials.authentication.password = mqtt_config_->mqtt_password.c_str();
    cfg.session.keepalive = 30;
    cfg.session.disable_clean_session = false;
    cfg.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
    cfg.network.timeout_ms = 1500;
    cfg.network.reconnect_timeout_ms = 10000;
    cfg.buffer.size = 1024;
    cfg.task.stack_size = 6144;
    cfg.outbox.limit = 8192;
    mqtt_client_ = esp_mqtt_client_init(&cfg);
    if (!mqtt_client_ || esp_mqtt_client_register_event(mqtt_client_, MQTT_EVENT_ANY, mqtt_event_, this) != ESP_OK ||
        esp_mqtt_client_start(mqtt_client_) != ESP_OK) {
      if (mqtt_client_) { esp_mqtt_client_destroy(mqtt_client_); mqtt_client_ = nullptr; }
      mqtt_message_("MQTT konnte nicht gestartet werden"); mqtt_next_check_ = now + 10000;
    }
    return;
  }
  if (!mqtt_connected_) return;
  auto generation = mqtt_generation_.load();
  if (generation != mqtt_seen_generation_) {
    mqtt_seen_generation_ = generation; telemetry_.clear();
    subscriptions_.reset();
    mqtt_subscriptions_ = 0; mqtt_subacks_ = 0;
    MqttAck old;
    while (xQueueReceive(mqtt_ack_queue_, &old, 0) == pdTRUE) {}
    mqtt_last_observation_ = 0;
  }
  MqttAck ack;
  while (xQueueReceive(mqtt_ack_queue_, &ack, 0) == pdTRUE) {
    if (ack.generation != generation) continue;
    subscriptions_.acknowledge(ack.id, ack.accepted);
    if (!ack.accepted) mqtt_message_("Broker hat Befehls-Topic abgelehnt; erneuter Versuch folgt");
  }
  mqtt_subacks_ = subscriptions_.confirmed();
  size_t index = 0;
  mqtt_subscriptions_ = 0;
  for (const auto &d : c->devices) if (d.enabled && !d.command_topic.empty()) {
    ++mqtt_subscriptions_;
    if (subscriptions_.due(index, now)) {
      const int id = esp_mqtt_client_subscribe(mqtt_client_, d.command_topic.c_str(), 0);
      subscriptions_.sent(index, id, now);
      if (id < 0) mqtt_message_("Topic-Abonnement fehlgeschlagen; erneuter Versuch folgt");
      // At most one subscription per MQTT-owner pass; never from the main loop.
      break;
    }
    ++index;
  }
  // Readiness counts all configured command topics, including still pending ones.
  mqtt_subscriptions_ = 0;
  for (const auto &d : c->devices)
    if (d.enabled && !d.command_topic.empty()) ++mqtt_subscriptions_;
  mqtt_publish_state_();
}

void FritzboxAha::mqtt_publish_state_() {
  std::vector<protocol::Thermostat> devices;
  uint32_t observed;
  xSemaphoreTake(web_mutex_, portMAX_DELAY);
  observed = web_observation_at_;
  bool fresh = runtime_config_->revision == mqtt_config_->revision && web_revision_ == mqtt_config_->revision && web_last_.device_count >= 0 &&
      web_last_.authenticated && web_last_.connected && web_millis() - observed <= 120000;
  if (fresh && observed != mqtt_last_observation_) devices = web_devices_;
  xSemaphoreGive(web_mutex_);
  if (!fresh) { telemetry_.clear(); mqtt_pending_metrics_ = 0; return; }
  if (fresh && observed != mqtt_last_observation_) {
  for (const auto &d : mqtt_config_->devices) {
    for (const auto &t : devices) if (t.ain == d.ain && t.outlet == d.outlet && t.present == "1") {
      auto publish = [&](const std::string &topic, double value, const char *format = "%.1f") {
        if (topic.empty() || !std::isfinite(value)) return;
        char payload[24]; std::snprintf(payload, sizeof(payload), format, value);
        // Retained measurements, with bounded outbox and broker PUBACK evidence.
        telemetry_.put(topic, payload, observed);
      };
      if (d.outlet) {
        const int state = protocol::outlet_state(t);
        if (state >= 0) publish(d.state_topic, state, "%.0f");
        publish(d.power_topic, protocol::meter_value(t.power), "%.3f");
        publish(d.energy_topic, protocol::meter_value(t.energy), "%.3f");
        publish(d.voltage_topic, protocol::meter_value(t.voltage), "%.3f");
        publish(d.temperature_topic, protocol::decimal_temperature(t.celsius));
        break;
      }
      publish(d.actual_topic, protocol::actual_temperature(t));
      publish(d.target_topic, protocol::target_temperature(t));
      publish(d.battery_topic, protocol::battery_percent(t), "%.0f");
    }
  }
  mqtt_last_observation_ = observed;
  }
  telemetry_.expire(web_millis());
  if (const auto *row = telemetry_.front()) {
    if (esp_mqtt_client_enqueue(mqtt_client_, row->topic.c_str(), row->payload.c_str(), 0, 1, true, false) >= 0)
      telemetry_.accepted();
  }
  mqtt_pending_metrics_ = telemetry_.size();
  mqtt_outbox_bytes_ = esp_mqtt_client_get_outbox_size(mqtt_client_);
}

bool FritzboxAha::mqtt_test_() {
  // Broker round trip uses only the reserved sentinel, never a thermostat value.
  if (!mqtt_client_ || !mqtt_connected_ || !mqtt_config_) return false;
  auto c = config_copy_();
  if (c->revision != mqtt_config_->revision || !mqtt_subacks_) return false;
  for (const auto &d : c->devices) if (d.enabled && !d.command_topic.empty())
    return esp_mqtt_client_enqueue(mqtt_client_, d.command_topic.c_str(), "9.9", 3, 0, false, true) >= 0;
  return false;
}

}  // namespace esphome::fritzbox_aha
