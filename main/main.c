#include <inttypes.h>
#include "driver/touch_sens.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "ble.h"
#include "history.h"
#include "network.h"
#include "ota.h"
#include "display.h"
#include "solve_timer.h"

#define TOUCH_ON_PERMILLE 15
#define TOUCH_OFF_PERMILLE 10
#define DEBOUNCE_US 15000

typedef struct {
    touch_channel_handle_t channel;
    bool touched;
    bool candidate;
    int64_t candidate_since_us;
} touch_pad_t;

typedef struct {
    int channel;
    uint8_t hand;
} electrode_t;

static const electrode_t electrodes[] = {
    {4, PAD_LEFT},
#ifdef CONFIG_CUBE_TIMER_FOUR_ELECTRODES
    {5, PAD_LEFT},
    {6, PAD_RIGHT},
    {7, PAD_RIGHT},
#else
    {5, PAD_RIGHT},
#endif
};

#define ELECTRODE_COUNT (sizeof(electrodes) / sizeof(electrodes[0]))
static touch_pad_t pads[ELECTRODE_COUNT];

static void touch_start(void)
{
    touch_sensor_sample_config_t sample =
        TOUCH_SENSOR_V2_DEFAULT_SAMPLE_CONFIG(500, TOUCH_VOLT_LIM_L_0V5, TOUCH_VOLT_LIM_H_2V2);
    touch_sensor_config_t config = TOUCH_SENSOR_DEFAULT_BASIC_CONFIG(1, &sample);
    touch_sensor_handle_t sensor;
    ESP_ERROR_CHECK(touch_sensor_new_controller(&config, &sensor));

    touch_channel_config_t channel = {
        .active_thresh = {2000},
        .charge_speed = TOUCH_CHARGE_SPEED_7,
        .init_charge_volt = TOUCH_INIT_CHARGE_VOLT_DEFAULT,
    };
    for (unsigned i = 0; i < ELECTRODE_COUNT; ++i) {
        ESP_ERROR_CHECK(touch_sensor_new_channel(sensor, electrodes[i].channel, &channel, &pads[i].channel));
    }
    touch_sensor_filter_config_t filter = TOUCH_SENSOR_DEFAULT_FILTER_CONFIG();
    ESP_ERROR_CHECK(touch_sensor_config_filter(sensor, &filter));
    ESP_ERROR_CHECK(touch_sensor_enable(sensor));
    for (unsigned i = 0; i < 3; ++i) {
        ESP_ERROR_CHECK(touch_sensor_trigger_oneshot_scanning(sensor, 200));
    }
    ESP_ERROR_CHECK(touch_sensor_disable(sensor));
    for (unsigned i = 0; i < ELECTRODE_COUNT; ++i) {
        uint32_t benchmark;
        ESP_ERROR_CHECK(touch_channel_read_data(pads[i].channel, TOUCH_CHAN_DATA_TYPE_BENCHMARK, &benchmark));
        channel.active_thresh[0] = (uint64_t)benchmark * TOUCH_ON_PERMILLE / 1000;
        ESP_ERROR_CHECK(touch_sensor_reconfig_channel(pads[i].channel, &channel));
        ESP_LOGI("touch", "GPIO%d idle benchmark: %" PRIu32, electrodes[i].channel, benchmark);
    }
    ESP_ERROR_CHECK(touch_sensor_enable(sensor));
    ESP_ERROR_CHECK(touch_sensor_start_continuous_scanning(sensor));
}

static bool is_touched(touch_pad_t *pad, int64_t now_us)
{
    uint32_t benchmark;
    uint32_t smooth;
    ESP_ERROR_CHECK(touch_channel_read_data(pad->channel, TOUCH_CHAN_DATA_TYPE_BENCHMARK, &benchmark));
    ESP_ERROR_CHECK(touch_channel_read_data(pad->channel, TOUCH_CHAN_DATA_TYPE_SMOOTH, &smooth));
    uint32_t threshold = pad->touched ? TOUCH_OFF_PERMILLE : TOUCH_ON_PERMILLE;
    bool detected = benchmark > 0 && smooth > benchmark &&
                    (uint64_t)(smooth - benchmark) * 1000 >= (uint64_t)benchmark * threshold;
    if (detected != pad->candidate) {
        pad->candidate = detected;
        pad->candidate_since_us = now_us;
    } else if (now_us - pad->candidate_since_us >= DEBOUNCE_US) {
        pad->touched = detected;
    }
    return pad->touched;
}

void app_main(void)
{
    display_start();
    display_update(TIMER_IDLE, 0, 0);
    ESP_LOGI("timer", "Keep both pads clear during startup");
    touch_start();
    esp_err_t storage_error = history_init();
    esp_err_t nvs_error = nvs_flash_init();
    ESP_ERROR_CHECK_WITHOUT_ABORT(storage_error);
    ESP_ERROR_CHECK_WITHOUT_ABORT(nvs_error);
    esp_err_t ble_error = solve_ble_start();
    if (ble_error != ESP_OK) {
        ESP_LOGW("timer", "BLE unavailable (%s)", esp_err_to_name(ble_error));
    }

    esp_err_t network_error = network_start();
    ESP_ERROR_CHECK_WITHOUT_ABORT(network_error);
    bool checked_boot = false;

    solve_timer_t timer = {0};
    int64_t last_frame_us = 0;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        int64_t now_us = esp_timer_get_time();
        uint8_t active = 0;
        for (unsigned i = 0; i < ELECTRODE_COUNT; ++i) {
            if (is_touched(&pads[i], now_us)) {
                active |= electrodes[i].hand;
            }
        }

        timer_state_t previous = timer.state;
        if (ota_allow_timing(previous == TIMER_IDLE && active == 0)) {
            solve_timer_update(&timer, active, now_us);
        }
        network_timer_update(&timer, active);
        if (!checked_boot && now_us >= 5000000) {
            ota_boot_check(storage_error == ESP_OK && nvs_error == ESP_OK &&
                           ble_error == ESP_OK && network_error == ESP_OK);
            checked_boot = true;
        }
        if (timer.state == TIMER_STOPPED && previous == TIMER_RUNNING) {
            int64_t milliseconds = timer.elapsed_us / 1000;
            solve_ble_publish(milliseconds > UINT32_MAX ? UINT32_MAX - 1 : (uint32_t)milliseconds);
            history_submit(timer.start_us, timer.elapsed_us);
            ESP_LOGI("timer", "Solve: %" PRId64 " ms", milliseconds);
        }
        if (timer.state != previous || now_us - last_frame_us >= 33000) {
            display_update(timer.state, active, timer.elapsed_us);
            last_frame_us = now_us;
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(5));
    }
}
