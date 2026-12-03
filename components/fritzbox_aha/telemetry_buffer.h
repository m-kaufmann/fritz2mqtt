#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
namespace esphome::fritzbox_aha::gateway {
// Single MQTT-owner task. Slots keep FIFO position across newer observations.
class TelemetryBuffer {
 public:
  static constexpr size_t CAPACITY = 40;
  struct Item { std::string topic, payload; uint32_t observed; };
  void clear() { pending_.clear(); }
  bool put(const std::string &topic, const std::string &payload, uint32_t observed) {
    if (topic.empty() || topic.size() > 160 || payload.size() > 24) return false;
    for (auto &row : pending_) if (row.topic == topic) { row.payload = payload; row.observed = observed; return true; }
    if (pending_.size() >= CAPACITY || topic.size() > 160 || payload.size() > 24) return false;
    pending_.push_back({topic,payload,observed}); return true;
  }
  void expire(uint32_t now) {
    pending_.erase(std::remove_if(pending_.begin(),pending_.end(),[&](const auto &row){return uint32_t(now-row.observed)>120000;}),pending_.end());
  }
  const Item *front() const { return pending_.empty() ? nullptr : &pending_.front(); }
  void accepted() { if (!pending_.empty()) pending_.erase(pending_.begin()); }
  size_t size() const { return pending_.size(); }
 private:
  std::vector<Item> pending_;
};
}
