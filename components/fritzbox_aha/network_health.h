#pragma once
#include <cstdint>
namespace esphome::fritzbox_aha::gateway {
// Main-loop policy; external atomics provide evidence, never just a connected flag.
struct NetworkHealth {
  static constexpr uint32_t QUIET_MS=300000, COOLDOWN_MS=900000;
  uint32_t last_restart=0, restarts=0;
  bool due(uint32_t now,uint32_t healthy_at,uint32_t http_failures,uint32_t probe_failures,bool guarded) const {
    return !guarded && now>=QUIET_MS && uint32_t(now-healthy_at)>=QUIET_MS &&
      http_failures>=3 && probe_failures>=3 && (!restarts || uint32_t(now-last_restart)>=COOLDOWN_MS);
  }
  void restarted(uint32_t now) { last_restart=now; ++restarts; }
};
}
