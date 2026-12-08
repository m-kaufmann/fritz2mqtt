#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace esphome::fritzbox_aha::gateway {
class Subscriptions {
 public:
  struct Entry { int id = -1; bool confirmed = false; uint32_t sent_at = 0; };
  void reset() { entries_ = {}; }
  bool due(size_t i, uint32_t now) const {
    const auto &e = entries_[i];
    return !e.confirmed && (e.id < 0 || uint32_t(now-e.sent_at) >= 10000);
  }
  void sent(size_t i, int id, uint32_t now) { entries_[i] = {id, false, now}; }
  void acknowledge(int id, bool accepted) {
    for (auto &e : entries_) if (id >= 0 && e.id == id) { e.confirmed = accepted; return; }
  }
  unsigned confirmed() const {
    unsigned n = 0;
    for (const auto &e : entries_) if (e.confirmed) ++n;
    return n;
  }
 private:
  std::array<Entry, 8> entries_{};
};
}
