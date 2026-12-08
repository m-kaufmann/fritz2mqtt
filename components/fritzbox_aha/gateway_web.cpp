#include "fritzbox_aha.h"
#include "gateway_json.h"
#include "gateway_page.h"
#include "gateway_icon.h"
#include "esphome/components/captive_portal/captive_portal.h"
#include "esphome/components/json/json_util.h"
#include "esphome/components/wifi/scan_list.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "nvs.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include "esp_crt_bundle.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "esphome/core/log.h"
#include "esp_system.h"

namespace esphome::fritzbox_aha {
static uint32_t web_millis() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }
static constexpr size_t CONFIG_LIMIT = gateway::HttpRequestBody::MAX_BYTES;

std::shared_ptr<const gateway::Config> FritzboxAha::config_copy_() {
  xSemaphoreTake(web_mutex_, portMAX_DELAY);
  auto config = runtime_config_;
  xSemaphoreGive(web_mutex_);
  return config;
}

void FritzboxAha::init_web_() {
  web_mutex_ = xSemaphoreCreateMutex();
  if (!web_mutex_) { mark_failed(); return; }
  auto config = std::make_shared<gateway::Config>();
  config->host = host_; config->username = username_; config->password = password_;
  if (!thermostat_ain_.empty()) {
    gateway::Device device;
    device.ain = thermostat_ain_; device.name = "Thermostat"; device.base = "hkth_thermostat";
    device.enabled = allow_control_;
    config->devices.push_back(device);
  }
  nvs_handle_t handle;
  if (nvs_open(storage_namespace_.c_str(), NVS_READONLY, &handle) == ESP_OK) {
    size_t size = 0;
    if (nvs_get_blob(handle, "config_v1", nullptr, &size) == ESP_OK && size > 0 && size <= CONFIG_LIMIT) {
      std::string body(size, '\0');
      if (nvs_get_blob(handle, "config_v1", body.data(), &size) == ESP_OK) {
        auto restored = std::make_shared<gateway::Config>();
        std::string error;
        if (decode_config_(body, *config, *restored, error)) config = restored;
        else web_command_message_ = "Gespeicherte Einrichtung ungueltig; YAML-Grundwerte aktiv";
      }
    }
    nvs_close(handle);
  }
  runtime_config_ = config;
  auto *wifi = wifi::global_wifi_component;
  wifi->add_scan_results_listener(this);
  auto ap = wifi->get_ap();
  ap.set_ssid("FRITZ2MQTT-" + get_mac_address().substr(6));
  ap.set_password("");
  wifi->set_ap(ap);
  wifi->set_ap_timeout(60000);
  wifi->set_reboot_timeout(0);
  if (config->wifi_configured) {
    // Register both stored profiles before WiFi chooses its initial connection.
    wifi->clear_sta();
    wifi->init_sta(config->wifi.size());
    for (const auto &profile : config->wifi) {
      if (profile.ssid.empty()) continue;
      wifi::WiFiAP station;
      station.set_ssid(profile.ssid);
      station.set_password(profile.password);
      wifi->add_sta(station);
    }
  }
  host_ = config->host; username_ = config->username; password_ = config->password;
  applied_revision_ = config->revision;
  char token[33];
  std::snprintf(token, sizeof(token), "%08lx%08lx%08lx%08lx", static_cast<unsigned long>(esp_random()),
      static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()));
  csrf_token_ = token;
  // Set the open AP before WiFi starts, and register before the native web_server.
  web_server_base::global_web_server_base->add_handler(this);
}

void FritzboxAha::wifi_loop_() {
  if (wifi_restart_requested_.exchange(false))
    set_timeout("wifi_restart", 1500, []() { App.safe_reboot(); });
  wifi_scan_start_();
  // Migration: keep the already functioning network without reading it back
  // through HTTP. It becomes part of NVS on the next configuration save.
  auto *wifi = wifi::global_wifi_component;
  const bool connected = wifi->is_connected();
  const bool was_connected = network_ready_.exchange(connected);
  // Start only after association AND IP configuration. Do not wait for a poll
  // interval after boot/reconnect, and do not count missing WiFi as an AHA error.
  if (connected && !was_connected) { network_recovered_ = true; update(); }
  if (!connected) return;
  xSemaphoreTake(web_mutex_, portMAX_DELAY);
  if (!runtime_config_->wifi_configured && runtime_config_->wifi[0].ssid.empty()) {
    auto sta = wifi->get_sta();
    if (!sta.get_ssid().empty()) {
      auto next = std::make_shared<gateway::Config>(*runtime_config_);
      next->wifi[0].ssid = sta.get_ssid().c_str();
      next->wifi[0].password = sta.get_password().c_str();
      runtime_config_ = next;
    }
  }
  xSemaphoreGive(web_mutex_);
}

void FritzboxAha::wifi_scan_start_() {
  if (xSemaphoreTake(web_mutex_, 0) != pdTRUE) return;
  if (!wifi_scan_pending_) {
    xSemaphoreGive(web_mutex_);
    return;
  }
  wifi_scan_pending_ = false;
  wifi_scan_running_ = true;
  xSemaphoreGive(web_mutex_);

  auto *wifi = wifi::global_wifi_component;
  if (wifi->is_roaming()) {
    wifi_scan_finish_({}, "WLAN verbindet sich gerade. Bitte erneut versuchen.");
    return;
  }
  wifi->request_roaming_suppression();
  // Schedule a driver scan without changing ESPHome's STA connection state.
  // ESPHome consumes WIFI_EVENT_SCAN_DONE and owns the driver result buffer.
  wifi_scan_config_t scan{};
  scan.show_hidden = true;
  scan.scan_type = WIFI_SCAN_TYPE_ACTIVE;
  scan.scan_time.active.min = 100;
  scan.scan_time.active.max = 300;
  scan.scan_time.passive = 300;
  scan.home_chan_dwell_time = WIFI_SCAN_HOME_CHANNEL_DWELL_DEFAULT_TIME;
  scan.coex_background_scan = true;
  const auto result = esp_wifi_scan_start(&scan, false);
  if (result != ESP_OK) {
    ESP_LOGW("fritzbox_aha", "WLAN-Scan konnte nicht starten: %s", esp_err_to_name(result));
    wifi->release_roaming_suppression();
    wifi_scan_finish_({}, "WLAN-Scan konnte nicht starten. Bitte erneut versuchen.");
    return;
  }
  // ESPHome skips its listener callback when the driver reports zero records.
  set_timeout("wifi_scan", 8000, [this]() {
    wifi::global_wifi_component->release_roaming_suppression();
    ESP_LOGW("fritzbox_aha", "WLAN-Scan ohne Ergebnisrueckmeldung");
    wifi_scan_finish_({}, "Der WLAN-Treiber hat keine Scanergebnisse geliefert.");
  });
}

void FritzboxAha::on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) {
  xSemaphoreTake(web_mutex_, portMAX_DELAY);
  const bool scanning = wifi_scan_running_;
  xSemaphoreGive(web_mutex_);
  if (!scanning) return;
  cancel_timeout("wifi_scan");

  std::vector<WifiScanNetwork> networks;
  {
    for (const auto &result : results) {
      bool locked = false;
      if (wifi::should_show_scan_entry(results, result, locked))
        networks.push_back({result.get_ssid().str(), result.get_rssi(), locked});
    }
    std::sort(networks.begin(), networks.end(), [](const auto &a, const auto &b) { return a.rssi > b.rssi; });
    if (networks.size() > 32) networks.resize(32);
  }
  ESP_LOGD("fritzbox_aha", "WLAN-Scan: %zu APs, %zu sichtbare Netze", results.size(), networks.size());
  wifi::global_wifi_component->release_roaming_suppression();
  wifi_scan_finish_(std::move(networks), nullptr);
}

void FritzboxAha::wifi_scan_finish_(std::vector<WifiScanNetwork> networks, const char *error) {
  xSemaphoreTake(web_mutex_, portMAX_DELAY);
  wifi_scan_networks_ = std::move(networks);
  wifi_scan_error_ = error;
  wifi_scan_running_ = false;
  xSemaphoreGive(web_mutex_);
}

std::string FritzboxAha::wifi_scan_json_() {
  xSemaphoreTake(web_mutex_, portMAX_DELAY);
  auto body = gateway::build_json([&](JsonObject root) {
    root["busy"] = wifi_scan_pending_ || wifi_scan_running_;
    if (wifi_scan_error_) root["error"] = wifi_scan_error_;
    auto aps = root["aps"].to<JsonArray>();
    for (const auto &network : wifi_scan_networks_) {
      auto row = aps.add<JsonObject>();
      row["ssid"] = network.ssid;
      row["rssi"] = network.rssi;
      row["lock"] = network.locked;
    }
  });
  xSemaphoreGive(web_mutex_);
  return body;
}

void FritzboxAha::apply_runtime_config_() {
  auto c = config_copy_();
  if (c->revision == applied_revision_) return;
  if (c->host != host_ || c->username != username_ || c->password != password_) {
    host_ = c->host; username_ = c->username; password_ = c->password;
    sid_.clear(); failures_ = 0; retry_at_ = 0; protected_backoff_ = false; backoff_protected_ = false; discovered_.clear();
  }
  applied_revision_ = c->revision;
}

std::string FritzboxAha::config_json_(const gateway::Config &c, bool secrets) {
  return gateway::build_json([&](JsonObject r) {
    r["schema"] = 1; r["revision"] = c.revision; r["location"] = c.location;
    r["host"] = c.host; r["username"] = c.username;
    r["fritz_password_set"] = !c.password.empty();
    if (secrets) r["password"] = c.password;
    r["wifi_configured"] = c.wifi_configured;
    auto networks = r["wifi"].to<JsonArray>();
    for (const auto &w : c.wifi) {
      auto row = networks.add<JsonObject>();
      row["ssid"] = w.ssid; row["password_set"] = !w.password.empty();
      row["open"] = !w.ssid.empty() && w.password.empty();
      if (secrets) row["password"] = w.password;
    }
    auto mqtt = r["mqtt"].to<JsonObject>();
    mqtt["host"] = c.mqtt_host; mqtt["port"] = c.mqtt_port; mqtt["tls"] = c.mqtt_tls;
    mqtt["username"] = c.mqtt_username; mqtt["password_set"] = !c.mqtt_password.empty();
    mqtt["topic_prefix"] = c.mqtt_topic_prefix;
    if (secrets) mqtt["password"] = c.mqtt_password;
    auto rows = r["devices"].to<JsonArray>();
    for (const auto &d : c.devices) {
      auto row = rows.add<JsonObject>();
      row["ain"] = d.ain; row["name"] = d.name; row["enabled"] = d.enabled;
      row["unit"] = d.unit; row["base"] = d.base;
      row["actual_topic"] = d.actual_topic; row["target_topic"] = d.target_topic;
      row["outlet"] = d.outlet;
      row["state_topic"] = d.state_topic; row["power_topic"] = d.power_topic; row["energy_topic"] = d.energy_topic;
      row["voltage_topic"] = d.voltage_topic; row["temperature_topic"] = d.temperature_topic;
      row["command_topic"] = d.command_topic; row["battery_topic"] = d.battery_topic;
    }
  });
}

bool FritzboxAha::decode_config_(const std::string &body, const gateway::Config &previous,
                                gateway::Config &out, std::string &error) {
  if (body.size() > CONFIG_LIMIT) { error = "Einrichtung zu gross"; return false; }
  out = previous;
  bool parsed = json::parse_json(body, [&](JsonObject r) {
    auto string_field = [](JsonVariant v, std::string &dest) {
      if (!v.is<const char *>()) return false;
      dest = v.as<std::string>(); return true;
    };
    if (r["schema"] != 1 || !r["revision"].is<uint32_t>() || !string_field(r["location"], out.location) ||
        !string_field(r["host"], out.host) || !string_field(r["username"], out.username)) return false;
    out.revision = r["revision"].as<uint32_t>();
    if (!r["password"].isNull()) {
      std::string value;
      if (!string_field(r["password"], value)) return false;
      if (!value.empty()) out.password = value;
    }
    if (!r["wifi"].isNull()) {
      if (!r["wifi"].is<JsonArray>() || r["wifi"].size() != 2 || !r["wifi_configured"].is<bool>()) return false;
      out.wifi_configured = r["wifi_configured"].as<bool>();
      for (size_t i = 0; i < 2; i++) {
        auto row = r["wifi"][i]; auto &w = out.wifi[i];
        std::string ssid;
        if (!string_field(row["ssid"], ssid)) return false;
        // A replacement SSID must not silently inherit the old network password.
        if (ssid != w.ssid) {
          w.password.clear();
          for (const auto &old : previous.wifi) if (old.ssid == ssid) w.password = old.password;
        }
        if (ssid.empty()) w.password.clear();
        w.ssid = ssid;
        if (row["open"] == true) w.password.clear();
        else if (!row["password"].isNull()) {
          std::string value;
          if (!string_field(row["password"], value)) return false;
          if (!value.empty()) w.password = value;
        }
      }
    }
    auto mqtt = r["mqtt"].as<JsonObject>();
    if (mqtt.isNull() || !string_field(mqtt["host"], out.mqtt_host) || !string_field(mqtt["username"], out.mqtt_username) ||
        !mqtt["port"].is<unsigned>() || !mqtt["tls"].is<bool>()) return false;
    out.mqtt_port = mqtt["port"].as<unsigned>(); out.mqtt_tls = mqtt["tls"].as<bool>();
    if (!mqtt["topic_prefix"].isNull() && !string_field(mqtt["topic_prefix"], out.mqtt_topic_prefix)) return false;
    if (!mqtt["password"].isNull()) {
      std::string value;
      if (!string_field(mqtt["password"], value)) return false;
      if (!value.empty()) out.mqtt_password = value;
    }
    if (!r["devices"].is<JsonArray>() || r["devices"].size() > gateway::MAX_DEVICES) return false;
    out.devices.clear();
    const auto device_rows = r["devices"].as<JsonArray>();
    for (auto row : device_rows) {
      gateway::Device d;
      if (!string_field(row["ain"], d.ain) || !string_field(row["name"], d.name) || !string_field(row["unit"], d.unit) ||
          !string_field(row["base"], d.base) || !row["enabled"].is<bool>() ||
          !string_field(row["actual_topic"], d.actual_topic) || !string_field(row["target_topic"], d.target_topic) ||
          !string_field(row["command_topic"], d.command_topic) || !string_field(row["battery_topic"], d.battery_topic)) return false;
      if (!row["outlet"].isNull() && !row["outlet"].is<bool>()) return false;
      d.outlet = row["outlet"] == true;
      if (d.outlet &&
          (!string_field(row["state_topic"], d.state_topic) || !string_field(row["power_topic"], d.power_topic) ||
           !string_field(row["energy_topic"], d.energy_topic) || !string_field(row["voltage_topic"], d.voltage_topic) ||
           !string_field(row["temperature_topic"], d.temperature_topic))) return false;
      d.enabled = row["enabled"].as<bool>(); out.devices.push_back(d);
    }
    return true;
  });
  if (!parsed) { error = "Einrichtungsformat ungueltig oder unvollstaendig"; return false; }
  error = gateway::validate(out);
  return error.empty();
}

bool FritzboxAha::save_config_(const gateway::Config &c) {
  auto body = config_json_(c, true);
  if (body.empty() || body.size() > CONFIG_LIMIT) return false;
  gateway::Config verified;
  std::string error;
  if (!decode_config_(body, c, verified, error)) return false;
  nvs_handle_t handle;
  if (nvs_open(storage_namespace_.c_str(), NVS_READWRITE, &handle) != ESP_OK) return false;
  bool ok = nvs_set_blob(handle, "config_v1", body.data(), body.size()) == ESP_OK && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return ok;
}

bool FritzboxAha::queue_temperature_(const std::string &ain, float target, std::string &error,
    uint32_t expected_revision, bool outlet, uint32_t received_at) {
  // All callers, including direct/legacy requests, preserve a pending target on 9.9.
  if (protocol::no_command(target)) {
    xSemaphoreTake(web_mutex_, portMAX_DELAY);
    command_buffer_.ignore(ain, web_millis());
    xSemaphoreGive(web_mutex_);
    return true;
  }
  xSemaphoreTake(web_mutex_, portMAX_DELAY);
  const uint32_t now = web_millis();
  auto reject = [&](const char *reason) {
    error = reason;
    command_buffer_.reject(ain, error, now);
    xSemaphoreGive(web_mutex_);
    return false;
  };
  auto config = runtime_config_;
  const auto *mapping = gateway::find(*config, ain);
  if (firmware_state_.installing || firmware_action_ == 2) return reject("Firmwareinstallation aktiv");
  if (!requests_ || (expected_revision != UINT32_MAX && config->revision != expected_revision) ||
      !mapping || mapping->outlet != outlet || !mapping->enabled)
    return reject("Nicht gesendet: Geraet nicht freigegeben oder Einrichtung geaendert");
  // Known mappings may wait through transient network/session failures. The worker
  // obtains fresh device data and validates the session immediately before writing.
  Command command;
  std::snprintf(command.ain, sizeof(command.ain), "%s", ain.c_str());
  command.target = target; command.outlet = outlet;
  command.created_at = received_at == UINT32_MAX ? now : received_at;
  command.revision = config->revision;
  if (!command_buffer_.enqueue(command, *config, now, error)) {
    xSemaphoreGive(web_mutex_); return false;
  }
  command_busy_ = command_buffer_.busy();
  if (!command_buffer_.running()) {
    web_command_ain_ = ain; web_command_message_ = "Auftrag gepuffert; Rueckmeldung wird geprueft";
  }
  xSemaphoreGive(web_mutex_);
  xSemaphoreGive(requests_);
  return true;
}

bool FritzboxAha::status_led_ready() {
  if (is_failed() || !web_mutex_ || xSemaphoreTake(web_mutex_, 0) != pdTRUE) return false;
  unsigned expected = 0;
  if (runtime_config_) {
    for (const auto &device : runtime_config_->devices)
      if (device.enabled && !device.command_topic.empty()) expected++;
  }
  const bool ready = runtime_config_ &&
      runtime_config_->revision == mqtt_active_revision_.load() &&
      web_revision_ == runtime_config_->revision &&
      web_last_.connected && web_last_.authenticated && web_last_.device_count >= 0 &&
      web_millis() - web_observation_at_ <= 120000 &&
      mqtt_connected_.load() && mqtt_seen_generation_ == mqtt_generation_.load() &&
      expected > 0 && mqtt_subscriptions_ == expected && mqtt_subacks_.load() >= expected;
  xSemaphoreGive(web_mutex_);
  return ready;
}

std::string FritzboxAha::status_json_() {
  xSemaphoreTake(web_mutex_, portMAX_DELAY);
  std::string body = gateway::build_json([&](JsonObject r) {
    r["csrf"] = csrf_token_; r["revision"] = runtime_config_->revision;
    r["location"] = runtime_config_->location;
    bool fresh = web_revision_ == runtime_config_->revision && web_last_.device_count >= 0 && web_millis() - web_observation_at_ <= 120000;
    r["connected"] = web_last_.connected; r["authenticated"] = web_last_.authenticated;
    r["fresh"] = fresh; r["diagnostic"] = web_last_.diagnostic; r["method"] = web_last_.method;
    r["device_count"] = web_last_.device_count; r["uptime"] = web_millis()/1000;
    auto network = r["network"].to<JsonObject>();
    network["reset_reason"] = static_cast<int>(esp_reset_reason());
    network["event_listeners_ready"] = wifi_events_registered_.load() && ip_events_registered_.load();
    network["main_loop_age_ms"] = web_millis() - last_loop_ms_.load();
    network["max_main_loop_gap_ms"] = max_loop_gap_ms_.load();
    network["wifi_connects"] = wifi_connects_.load(); network["wifi_disconnects"] = wifi_disconnects_.load();
    network["last_disconnect_ms"] = last_disconnect_ms_.load();
    network["last_disconnect_reason"] = last_disconnect_reason_.load();
    network["ip_acquired"] = ip_acquired_.load(); network["ip_lost"] = ip_lost_.load();
    network["recoveries"] = recovery_count_.load();
    network["transport_failures"] = transport_failures_.load();
    network["probe_failures"] = probe_failures_.load();
    network["probe_result"] = probe_result_.load();
    network["ap_starts"] = ap_starts_.load(); network["ap_stops"] = ap_stops_.load();
    auto http = r["http"].to<JsonObject>();
    http["requests"] = web_http_requests_; http["failures"] = web_http_failures_;
    auto observation = [&](JsonObject row, const HttpObservation &h) {
      row["operation"] = h.operation; row["phase"] = h.phase;
      row["at_ms"] = h.at_ms; row["elapsed_ms"] = h.elapsed_ms;
      row["status"] = h.status; row["complete"] = h.complete;
      row["bytes"] = h.bytes; row["error"] = h.error; row["errno"] = h.socket_error;
      row["read"] = h.last_read; row["wifi_connected"] = h.wifi_connected;
      row["rssi"] = h.rssi; row["free_heap"] = h.heap;
      row["task_errno"] = h.task_errno; row["transport_error"] = h.transport_error;
      row["transport_detail"] = h.transport_detail; row["channel"] = h.channel;
      row["ap_bssid"] = h.ap_bssid;
    };
    observation(http["last"].to<JsonObject>(), web_http_last_);
    if (web_http_failures_) observation(http["last_failure"].to<JsonObject>(), web_http_failure_);
    else http["last_failure"] = nullptr;
    r["mqtt"] = mqtt_status_text_;
    r["mqtt_connected"] = mqtt_connected_.load();
    r["mqtt_generation"] = mqtt_generation_.load();
    r["mqtt_pending_metrics"] = mqtt_pending_metrics_.load();
    r["mqtt_outbox_bytes"] = mqtt_outbox_bytes_.load();
    r["mqtt_notice_drops"] = mqtt_notice_drops_.load();
    r["mqtt_rx"] = mqtt_rx_.load(); r["mqtt_ignored"] = mqtt_ignored_.load();
    r["mqtt_rejected"] = mqtt_rejected_.load(); r["mqtt_accepted"] = mqtt_accepted_.load();
    r["mqtt_pubacks"] = mqtt_acks_.load(); r["mqtt_subacks"] = mqtt_subacks_.load();
    r["mqtt_last_input"] = mqtt_last_input_;
    auto *wifi = wifi::global_wifi_component;
    r["wifi_connected"] = wifi->is_connected();
    r["wifi_configured"] = runtime_config_->wifi_configured;
    r["ap_active"] = wifi->is_ap_active();
    r["wifi_ssid"] = wifi->is_connected() ? std::string(wifi->get_sta().get_ssid().c_str()) : std::string();
    r["ap_ssid"] = std::string(wifi->get_ap().get_ssid().c_str());
    r["ap_address"] = "192.168.4.1";
    r["command_pending"] = command_buffer_.pending();
    r["command_max_age_ms"] = gateway::CommandBuffer::MAX_AGE_MS;
    r["busy"] = command_busy_.load(); r["command_ain"] = web_command_ain_; r["command_message"] = web_command_message_;
    auto rows = r["devices"].to<JsonArray>();
    std::set<std::string> emitted;
    auto append = [&](const protocol::Thermostat *t, const gateway::Device *cfg) {
      std::string ain = cfg ? cfg->ain : t->ain;
      if (!emitted.insert(ain).second) return;
      auto row = rows.add<JsonObject>(); row["ain"] = ain;
      row["name"] = cfg && (cfg->outlet || cfg->name != "Thermostat") ? cfg->name : t && !t->name.empty() ? t->name : cfg ? cfg->name : ain;
      row["model"] = t ? t->product : ""; row["configured"] = cfg != nullptr;
      row["enabled"] = cfg && cfg->enabled;
      auto cmd = row["command"].to<JsonObject>();
      cmd["pending"] = command_buffer_.waiting(ain);
      cmd["running"] = command_buffer_.running() && command_buffer_.active().ain == ain;
      if (const auto *d = command_buffer_.diagnostic(ain)) {
        cmd["state"] = d->state; cmd["message"] = d->message;
        cmd["id"] = d->id; cmd["at_ms"] = d->at_ms;
        if (std::isfinite(d->last_attempted_target)) cmd["last_attempted_target"] = d->last_attempted_target;
        cmd["accepted"] = d->accepted; cmd["replaced"] = d->replaced;
        cmd["ignored"] = d->ignored; cmd["rejected"] = d->rejected;
        cmd["overflow"] = d->overflow; cmd["expired"] = d->expired;
        cmd["attempted"] = d->attempted; cmd["finished"] = d->finished;
        cmd["deferred"] = d->deferred; cmd["superseded"] = d->superseded;
      }
      const bool outlet = cfg ? cfg->outlet : t->outlet;
      row["outlet"] = outlet;
      bool available = fresh && t && t->outlet == outlet && t->present == "1";
      row["available"] = available;
      row["ready"] = available && web_last_.connected && web_last_.authenticated && (t->error.empty() || t->error == "0");
      row["actual"] = nullptr; row["target"] = nullptr; row["battery"] = nullptr;
      if (outlet) {
        row["state"] = nullptr; row["power"] = nullptr; row["energy"] = nullptr;
        row["voltage"] = nullptr; row["temperature"] = nullptr;
        const int state = available ? protocol::outlet_state(*t) : -1;
        row["ready"] = available && web_last_.connected && web_last_.authenticated && state >= 0 && t->switch_lock != "1";
        if (available) {
          if (state >= 0) row["state"] = state;
          auto metric = [&](const char *key, double value) { if (std::isfinite(value)) row[key] = value; };
          metric("power", protocol::meter_value(t->power));
          metric("energy", protocol::meter_value(t->energy));
          metric("voltage", protocol::meter_value(t->voltage));
          metric("temperature", protocol::decimal_temperature(t->celsius));
          metric("temperature_offset", protocol::decimal_temperature(t->offset));
          row["switch_mode"] = t->switch_mode;
          row["switch_locked"] = t->switch_lock == "1";
          row["device_locked"] = t->switch_device_lock == "1";
        }
      } else if (available) {
        float actual = protocol::actual_temperature(*t), target = protocol::target_temperature(*t), battery = protocol::battery_percent(*t);
        if (std::isfinite(actual)) row["actual"] = actual;
        if (std::isfinite(target)) row["target"] = target;
        if (std::isfinite(battery)) row["battery"] = battery;
        row["mode"] = protocol::target_mode(*t); row["battery_low"] = t->battery_low;
        row["error"] = t->error;
      }
      row["valve"] = nullptr; row["battery_voltage"] = nullptr;
    };
    for (const auto &cfg : runtime_config_->devices) {
      const protocol::Thermostat *found = nullptr;
      for (const auto &t : web_devices_) if (t.ain == cfg.ain) found = &t;
      append(found, &cfg);
    }
    for (const auto &t : web_devices_) if (rows.size() < 32) append(&t, gateway::find(*runtime_config_, t.ain));
  });
  xSemaphoreGive(web_mutex_);
  return body;
}

bool FritzboxAha::canHandle(AsyncWebServerRequest *request) const {
  char buffer[AsyncWebServerRequest::URL_BUF_SIZE];
  auto url = request->url_to(buffer);
#ifdef USE_CAPTIVE_PORTAL
  // Keep ESPHome's DNS and scan results while routing setup to our own NVS-backed form.
  if (request->method() == HTTP_GET && captive_portal::global_captive_portal != nullptr &&
      captive_portal::global_captive_portal->is_active()) return url != "/config.json";
#endif
  if (url == "/") return !request->hasParam("esphome");
  return url == "/favicon.ico" || url == "/apple-touch-icon.png" || url == "/gateway/" || url == "/gateway" || url == "/gateway/api/status" ||
         url == "/gateway/api/firmware" || url == "/gateway/api/firmware/check" || url == "/gateway/api/firmware/install" ||
         url == "/gateway/api/wifi/scan" || url == "/gateway/api/mqtt-test" || url == "/gateway/api/config" || url == "/gateway/api/target" || url == "/gateway/api/poll";
}

void FritzboxAha::serve_json_(AsyncWebServerRequest *request, int code, const std::string &body) {
  if (body.empty()) {
    auto *failed = request->beginResponse(500, "application/json", "{\"error\":\"Antwortspeicher erschoepft\"}");
    request->send(failed);
    return;
  }
  auto *response = request->beginResponse(code, "application/json; charset=utf-8", body);
  // ESPHome IDF 2026.6.4 maps most status codes (including 202) to 500.
  // Set the actual IDF status after beginResponse(), which initializes it.
  const char *status = code == 202 ? "202 Accepted" : code == 400 ? "400 Bad Request" :
      code == 409 ? "409 Conflict" : code == 404 ? "404 Not Found" : code == 403 ? "403 Forbidden" : code == 405 ? "405 Method Not Allowed" : nullptr;
  if (status) httpd_resp_set_status(*request, status);
  response->addHeader("Cache-Control", "no-store"); request->send(response);
}

void FritzboxAha::handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
  if (index == 0) body_request_ = request;
  request_body_.append(data, len, index, total);
}

void FritzboxAha::handleRequest(AsyncWebServerRequest *request) {
  // Consume callback state even when header validation below rejects the POST.
  // No request payloads (which can contain passwords) are logged.
  std::string body;
  const bool delivered = body_request_ == request;
  const bool body_complete = delivered && request_body_.take(request->contentLength(), body);
  body_request_ = nullptr;
  request_body_.reset();
  char buffer[AsyncWebServerRequest::URL_BUF_SIZE];
  auto url = request->url_to(buffer);
  auto fail = [&](int code, const std::string &message) {
    std::string body = gateway::build_json([&](JsonObject r) { r["error"] = message; }); serve_json_(request, code, body);
  };
  if (request->method() == HTTP_GET) {
    last_web_ok_ms_ = web_millis();
    if (url == "/favicon.ico") {
      request->send(request->beginResponse(200, "image/vnd.microsoft.icon", GATEWAY_FAVICON, sizeof(GATEWAY_FAVICON)));
      return;
    }
    if (url == "/apple-touch-icon.png") {
      auto *response = request->beginResponse(200, "image/png", GATEWAY_TOUCH_ICON, sizeof(GATEWAY_TOUCH_ICON));
      request->send(response);
      return;
    }
    if (url == "/gateway/api/firmware") { serve_json_(request, 200, firmware_json_()); return; }
    if (url == "/gateway/api/status") { serve_json_(request, 200, status_json_()); return; }
    if (url == "/gateway/api/wifi/scan") { serve_json_(request, 200, wifi_scan_json_()); return; }
    if (url == "/gateway/api/config") { serve_json_(request, 200, config_json_(*config_copy_(), false)); return; }
    if (url == "/" || url == "/gateway" || url == "/gateway/") {
      auto *response = request->beginResponse(200, "text/html; charset=utf-8",
          reinterpret_cast<const uint8_t *>(GATEWAY_PAGE), sizeof(GATEWAY_PAGE)-1);
      response->addHeader("Cache-Control", "no-store"); request->send(response); return;
    }
#ifdef USE_CAPTIVE_PORTAL
    if (!url.starts_with("/gateway/api/") && captive_portal::global_captive_portal != nullptr &&
        captive_portal::global_captive_portal->is_active()) {
      request->redirect("http://192.168.4.1/gateway/");
      return;
    }
#endif
    fail(405, "POST erforderlich"); return;
  }
  if (request->method() != HTTP_POST) { fail(405, "Methode nicht erlaubt"); return; }
  auto origin = request->get_header("Origin"), host = request->get_header("Host"), token = request->get_header("X-Gateway-Token");
  if (!origin.has_value() || !host.has_value() || *origin != "http://" + *host || !token.has_value() || *token != csrf_token_) {
    fail(403, "Seite neu laden und erneut versuchen"); return;
  }
  auto content_type = request->get_header("Content-Type");
  if (!content_type.has_value() || content_type->find("application/json") != 0 || request->contentLength() > CONFIG_LIMIT) {
    fail(400, "JSON erforderlich oder Anfrage zu gross"); return;
  }
  if (delivered) {
    if (!body_complete) { fail(400, "Anfrage unvollstaendig"); return; }
  } else {
    // ESPHome 2026.6 leaves JSON unread; 2026.10 supplies it through handleBody.
    // Never read the same payload twice. The legacy path remains supported.
    body.resize(request->contentLength()); size_t offset = 0;
    httpd_req_t *raw = *request;
    while (offset < body.size()) {
      int n = httpd_req_recv(raw, body.data()+offset, body.size()-offset);
      if (n <= 0) { fail(400, "Anfrage unvollstaendig"); return; }
      offset += n;
    }
  }
  if (url == "/gateway/api/firmware/check" || url == "/gateway/api/firmware/install") {
    const bool install = url == "/gateway/api/firmware/install";
    std::string version, error;
    bool valid = json::parse_json(body, [&](JsonObject r) {
      if (!install) return r.size() == 0;
      if (r.size() != 2 || !r["confirm"].is<bool>() || !r["confirm"].as<bool>() || !r["version"].is<const char *>()) return false;
      version = r["version"].as<std::string>(); return version.size() <= 32;
    });
    if (!valid) { fail(400, "Bestaetigung und angezeigte Version erforderlich"); return; }
    if (!firmware_request_(install, version, error)) { fail(409, error); return; }
    serve_json_(request, 202, "{\"accepted\":true}"); return;
  }
  if (url == "/gateway/api/wifi/scan") {
    if (!json::parse_json(body, [](JsonObject root) { return root.size() == 0; })) {
      fail(400, "Leeres JSON-Objekt erwartet");
      return;
    }
    xSemaphoreTake(web_mutex_, portMAX_DELAY);
    if (wifi_restart_requested_ || firmware_state_.installing || firmware_action_ == 2) {
      xSemaphoreGive(web_mutex_);
      fail(409, "WLAN-Scan gerade nicht verfuegbar");
      return;
    }
    if (!wifi_scan_running_ && !wifi_scan_pending_) {
      wifi_scan_networks_.clear();
      wifi_scan_error_ = nullptr;
      wifi_scan_pending_ = true;
    }
    xSemaphoreGive(web_mutex_);
    serve_json_(request, 202, "{\"accepted\":true}");
    return;
  }
  if (url == "/gateway/api/mqtt-test") {
    if (!mqtt_connected_) { fail(409, "MQTT nicht verbunden"); return; }
    mqtt_test_requested_ = true;
    serve_json_(request, 202, "{\"accepted\":true,\"test_value\":9.9}"); return;
  }
  if (url == "/gateway/api/poll") { update(); serve_json_(request, 202, "{\"accepted\":true}"); return; }
  if (url == "/gateway/api/target") {
    std::string ain; float target = NAN; bool outlet = false;
    bool parsed = json::parse_json(body, [&](JsonObject r) {
      if (!r["ain"].is<const char *>()) return false;
      ain = r["ain"].as<std::string>();
      outlet = r["on"].is<bool>();
      if (outlet ? !r["target"].isNull() : !r["on"].isNull() || !r["target"].is<float>()) return false;
      target = outlet ? static_cast<float>(r["on"].as<bool>()) : r["target"].as<float>();
      return true;
    });
    if (parsed && protocol::no_command(target)) {
      serve_json_(request, 200, "{\"ignored\":true,\"reason\":\"Kein Stellauftrag (9.9); nichts gesendet\"}"); return;
    }
    std::string error;
    if (!parsed || !queue_temperature_(ain, target, error, UINT32_MAX, outlet)) { fail(409, parsed ? error : "Auftrag ungueltig"); return; }
    serve_json_(request, 202, "{\"accepted\":true}"); return;
  }
  if (url == "/gateway/api/config") {
    auto old = config_copy_(); auto next = std::make_shared<gateway::Config>(); std::string error;
    if (!decode_config_(body, *old, *next, error)) { fail(400, error); return; }
    xSemaphoreTake(web_mutex_, portMAX_DELAY);
    if (firmware_state_.installing || firmware_action_ == 2 || command_busy_ || next->revision != runtime_config_->revision) {
      xSemaphoreGive(web_mutex_); fail(409, "Auftrag aktiv oder Einrichtung inzwischen geaendert; neu laden"); return;
    }
    bool wifi_changed = next->wifi != old->wifi || next->wifi_configured != old->wifi_configured;
    if (wifi_changed && (wifi_scan_pending_ || wifi_scan_running_)) {
      xSemaphoreGive(web_mutex_); fail(409, "Bitte WLAN-Scan abwarten und erneut speichern"); return;
    }
    next->revision++;
    if (!save_config_(*next)) { xSemaphoreGive(web_mutex_); fail(500, "Speichern fehlgeschlagen; bisheriger Stand bleibt aktiv"); return; }
    runtime_config_ = next;
    xSemaphoreGive(web_mutex_);
    if (wifi_changed) wifi_restart_requested_ = true;
    update(); serve_json_(request, 200, wifi_changed ? "{\"saved\":true,\"wifi_restarting\":true}" : "{\"saved\":true}"); return;
  }
  fail(404, "Nicht gefunden");
}
}  // namespace esphome::fritzbox_aha
