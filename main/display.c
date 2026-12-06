#include "display.h"

#include <string.h>
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define WIDTH 128
#define HEIGHT 64
#define OLED_ADDRESS 0x3c

typedef struct {
    timer_state_t state;
    uint8_t pads;
    uint32_t centiseconds;
} display_frame_t;

static QueueHandle_t frames;
static i2c_master_dev_handle_t oled;
static uint8_t pixels[1 + WIDTH * HEIGHT / 8];

static void rectangle(unsigned x, unsigned y, unsigned width, unsigned height)
{
    for (unsigned row = y; row < y + height; ++row) {
        for (unsigned col = x; col < x + width; ++col) {
            pixels[1 + (row / 8) * WIDTH + col] |= 1U << (row % 8);
        }
    }
}

static void digit(unsigned x, unsigned value)
{
    static const uint8_t segments[] = {
        0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f,
    };
    static const uint8_t shape[][4] = {
        {2, 0, 11, 3}, {12, 3, 3, 12}, {12, 18, 3, 12},
        {2, 30, 11, 3}, {0, 18, 3, 12}, {0, 3, 3, 12}, {2, 15, 11, 3},
    };
    for (unsigned i = 0; i < 7; ++i) {
        if (segments[value] & (1U << i)) {
            rectangle(x + shape[i][0], 12 + shape[i][1], shape[i][2], shape[i][3]);
        }
    }
}

static void display_task(void *arg)
{
    static const uint8_t init[] = {
        0x00, 0xae, 0xd5, 0x80, 0xa8, 0x3f, 0xd3, 0x00, 0x40,
        0x8d, 0x14, 0x20, 0x00, 0xa1, 0xc8, 0xda, 0x12, 0x81, 0x7f,
        0xd9, 0xf1, 0xdb, 0x40, 0xa4, 0xa6, 0xaf,
    };
    const uint8_t address[] = {0x00, 0x21, 0, 127, 0x22, 0, 7};
    display_frame_t frame;
    bool initialized = false;

    while (xQueueReceive(frames, &frame, portMAX_DELAY) == pdTRUE) {
        if (!initialized) {
            initialized = i2c_master_transmit(oled, init, sizeof(init), 20) == ESP_OK;
            if (!initialized) {
                ESP_LOGW("display", "SSD1306 not responding at 0x%02x", OLED_ADDRESS);
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
        }
        memset(pixels, 0, sizeof(pixels));
        pixels[0] = 0x40;
        unsigned minutes = frame.centiseconds / 6000;
        unsigned seconds = frame.centiseconds / 100 % 60;
        unsigned fraction = frame.centiseconds % 100;
        digit(4, minutes / 10);
        digit(22, minutes % 10);
        rectangle(41, 21, 3, 3);
        rectangle(41, 32, 3, 3);
        digit(48, seconds / 10);
        digit(66, seconds % 10);
        rectangle(85, 42, 3, 3);
        digit(92, fraction / 10);
        digit(110, fraction % 10);
        if (frame.pads & PAD_LEFT) {
            rectangle(4, 55, 30, 5);
        }
        if (frame.pads & PAD_RIGHT) {
            rectangle(94, 55, 30, 5);
        }
        if (frame.state == TIMER_READY) {
            rectangle(41, 55, 46, 5);
        }

        initialized = i2c_master_transmit(oled, address, sizeof(address), 20) == ESP_OK &&
                      i2c_master_transmit(oled, pixels, sizeof(pixels), 40) == ESP_OK;
    }
}

void display_start(void)
{
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = 8,
        .scl_io_num = 9,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
    };
    i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OLED_ADDRESS,
        .scl_speed_hz = 400000,
    };
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &device_config, &oled));
    frames = xQueueCreate(1, sizeof(display_frame_t));
    ESP_ERROR_CHECK(frames ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(display_task, "display", 3072, NULL, 4, NULL)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}

void display_update(timer_state_t state, uint8_t pads, int64_t elapsed_us)
{
    const uint32_t max_centiseconds = 599999; // 99:59.99
    int64_t centiseconds = elapsed_us / 10000;
    display_frame_t frame = {
        .state = state,
        .pads = pads,
        .centiseconds = centiseconds > max_centiseconds ? max_centiseconds : centiseconds,
    };
    xQueueOverwrite(frames, &frame);
}
