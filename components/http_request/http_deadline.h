#pragma once
#include <atomic>
#include <sys/socket.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

namespace esphome::http_request {
// The timer only shuts down the connected socket. The worker retains ownership
// and waits for the timer callback before closing/cleaning up the HTTP client.
class HttpDeadline {
 public:
  bool start(int socket, uint64_t remaining_us) {
    if (timer_ || socket < 0 || !remaining_us) return false;
    socket_ = socket;
    esp_timer_create_args_t args{};
    args.callback = [](void *arg) {
      auto *deadline = static_cast<HttpDeadline *>(arg);
      deadline->expired_ = true;
      shutdown(deadline->socket_, SHUT_RDWR);
    };
    args.arg = this;
    args.name = "aha_deadline";
    if (esp_timer_create(&args, &timer_) != ESP_OK) return false;
    if (esp_timer_start_once(timer_, remaining_us) == ESP_OK) return true;
    stop();
    return false;
  }
  void stop() {
    if (!timer_) return;
    esp_timer_stop_blocking(timer_, portMAX_DELAY);
    esp_timer_delete(timer_);
    timer_ = nullptr;
  }
  bool expired() const { return expired_.load(); }
  ~HttpDeadline() { stop(); }
 private:
  esp_timer_handle_t timer_ = nullptr;
  int socket_ = -1;
  std::atomic<bool> expired_{false};
};
// One absolute budget survives redirects. Arm on ON_CONNECTED, before the SDK
// sends request headers; stop on DISCONNECTED before SDK-internal socket close.
class HttpBudget {
 public:
  explicit HttpBudget(uint32_t duration_ms, uint32_t started_ms = now())
      : started_(started_ms), duration_(duration_ms) {}
  bool connected(int fd) {
    timer_.stop();
    const uint32_t elapsed = now() - started_;
    if (failed_ || timer_.expired() || elapsed >= duration_ ||
        !timer_.start(fd, uint64_t(duration_ - elapsed) * 1000)) {
      failed_ = true;
      if (fd >= 0) shutdown(fd, SHUT_RDWR);
      return false;
    }
    return true;
  }
  void disconnected() { timer_.stop(); }
  bool expired() const { return failed_ || timer_.expired() || uint32_t(now() - started_) >= duration_; }
  uint32_t remaining() const {
    const uint32_t elapsed = now() - started_;
    return elapsed >= duration_ ? 0 : duration_ - elapsed;
  }
 private:
  static uint32_t now() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }
  uint32_t started_, duration_;
  bool failed_ = false;
  HttpDeadline timer_;
};
}
