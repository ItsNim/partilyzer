// mock_esp_timer.cpp — stubs for esp_timer on IDF Linux target.
// The esp_timer component on Linux only ships headers, not sources.
//
// esp_timer_get_time()   — CLOCK_MONOTONIC, always needed by MQTT platform layer.
// esp_timer_create()     — allocates a simple struct with callback + arg.
// esp_timer_start_periodic() — spawns a pthread that fires the callback repeatedly.
// esp_timer_stop()       — sets a flag to terminate the thread.

#include <cstdint>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <unistd.h>

extern "C" {
#include "esp_timer.h"
#include "esp_err.h"

// ---- esp_timer_get_time -------------------------------------------------------

int64_t esp_timer_get_time(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec)  * 1000000LL
         + static_cast<int64_t>(ts.tv_nsec) / 1000LL;
}

// ---- Minimal periodic timer implementation -----------------------------------

struct esp_timer {
    esp_timer_cb_t  callback;
    void           *arg;
    volatile int    stop_flag;
    uint64_t        period_us;
    pthread_t       thread;
};

struct thread_arg {
    esp_timer *timer;
};

static void *timer_thread(void *arg_)
{
    auto *ta    = static_cast<thread_arg *>(arg_);
    esp_timer *t = ta->timer;
    delete ta;

    while (!t->stop_flag) {
        // Sleep for period in 100 ms chunks to allow stop_flag to be seen.
        uint64_t remaining = t->period_us;
        while (remaining > 0 && !t->stop_flag) {
            uint64_t chunk = (remaining > 100000ULL) ? 100000ULL : remaining;
            usleep(static_cast<useconds_t>(chunk));
            remaining -= chunk;
        }
        if (!t->stop_flag) {
            t->callback(t->arg);
        }
    }
    return nullptr;
}

esp_err_t esp_timer_create(const esp_timer_create_args_t *args,
                            esp_timer_handle_t            *out)
{
    auto *t      = new esp_timer{};
    t->callback  = args->callback;
    t->arg       = args->arg;
    t->stop_flag = 1;   // not running yet
    *out = t;
    return ESP_OK;
}

esp_err_t esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t period_us)
{
    timer->stop_flag = 0;
    timer->period_us = period_us;
    auto *ta = new thread_arg{timer};
    pthread_create(&timer->thread, nullptr, timer_thread, ta);
    pthread_detach(timer->thread);
    return ESP_OK;
}

esp_err_t esp_timer_stop(esp_timer_handle_t timer)
{
    timer->stop_flag = 1;
    return ESP_OK;
}

} // extern "C"
