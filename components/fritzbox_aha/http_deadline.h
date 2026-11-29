#pragma once
#include <atomic>
#include <sys/socket.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

namespace esphome::fritzbox_aha {
// The timer only shuts down the connected socket. The worker retains ownership
// and waits for the timer callback before closing/cleaning up the HTTP client.
class HttpDeadline {
 public:
  bool start(int socket, uint64_t remaining_us) {
    if (socket < 0 || !remaining_us) return false;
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
}
