#pragma once
#include <condition_variable>
#include <mutex>
#include <thread>
#include <chrono>
using esp_err_t = int;
constexpr int ESP_OK = 0;
struct esp_timer_create_args_t { void (*callback)(void *); void *arg; const char *name; };
struct TestTimer {
  esp_timer_create_args_t args;
  std::mutex mutex;
  std::condition_variable cv;
  bool cancelled = false;
  std::thread task;
};
using esp_timer_handle_t = TestTimer*;
inline int esp_timer_create(esp_timer_create_args_t *a, esp_timer_handle_t *t) { *t=new TestTimer;(*t)->args=*a;return 0; }
inline int esp_timer_start_once(TestTimer *t, uint64_t us) {
 t->task=std::thread([t,us]{
   std::unique_lock<std::mutex> lock(t->mutex);
   if(t->cv.wait_for(lock,std::chrono::microseconds(us),[t]{return t->cancelled;}))return;
   lock.unlock();t->args.callback(t->args.arg);
 });return 0;
}
inline int esp_timer_stop_blocking(TestTimer *t, uint32_t) {
 {std::lock_guard<std::mutex> lock(t->mutex);t->cancelled=true;}
 t->cv.notify_one();if(t->task.joinable())t->task.join();return 0;
}
inline int esp_timer_delete(TestTimer *t) { delete t;return 0; }

inline int64_t esp_timer_get_time() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
