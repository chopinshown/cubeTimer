#include "history.h"

#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#define MIN_DURATION_US 20000000LL
#define PARTITION "solves"

static nvs_handle_t store;
static SemaphoreHandle_t lock;
static QueueHandle_t events;
static solve_record_t records[HISTORY_LIMIT];
// Oldest to newest, followed by free slots. IDs survive deletion and reboot.
static uint16_t order[HISTORY_LIMIT];
static unsigned count;
static uint64_t latest_id;
static uint64_t boot_last_id;
static atomic_bool synced;
static esp_err_t storage_error;

static void slot_key(unsigned slot, char key[16])
{
    snprintf(key, 16, "s%u", slot);
}

static int compare_slots(const void *left, const void *right)
{
    const solve_record_t *a = &records[*(const uint16_t *)left];
    const solve_record_t *b = &records[*(const uint16_t *)right];
    uint64_t a_id = a->duration_us ? a->id : UINT64_MAX;
    uint64_t b_id = b->duration_us ? b->id : UINT64_MAX;
    return (a_id > b_id) - (a_id < b_id);
}

// Caller holds lock across the flash write and the corresponding index update.
static esp_err_t persist(unsigned slot, solve_record_t record)
{
    char key[16];
    slot_key(slot, key);
    esp_err_t err = nvs_set_blob(store, key, &record, sizeof(record));
    if (err == ESP_OK) {
        err = nvs_commit(store);
    }
    storage_error = err;
    if (err == ESP_OK) {
        records[slot] = record;
    }
    if (err != ESP_OK) {
        ESP_LOGE("history", "Write failed: %s", esp_err_to_name(err));
    }
    return err;
}

static int64_t epoch_offset(void)
{
    struct timeval now;
    gettimeofday(&now, NULL);
    return (int64_t)now.tv_sec * 1000000 + now.tv_usec - esp_timer_get_time();
}

static void history_task(void *arg)
{
    solve_record_t record;
    while (xQueueReceive(events, &record, portMAX_DELAY)) {
        // A zero-duration event marks the first successful SNTP update.
        if (!record.duration_us) {
            int64_t offset = epoch_offset();
            for (unsigned i = 0; i < HISTORY_LIMIT; ++i) {
                xSemaphoreTake(lock, portMAX_DELAY);
                solve_record_t pending = records[i];
                if (pending.id > boot_last_id && pending.start_us < 0) {
                    pending.start_us = offset - pending.start_us;
                    persist(i, pending);
                }
                xSemaphoreGive(lock);
            }
            continue;
        }

        xSemaphoreTake(lock, portMAX_DELAY);
        record.id = latest_id + 1;
        // Negative times encode uptime until the clock is set on this boot.
        if (record.start_us < 0 && atomic_load(&synced)) {
            record.start_us = epoch_offset() - record.start_us;
        }
        unsigned slot = count == HISTORY_LIMIT ? order[0] : order[count];
        if (persist(slot, record) == ESP_OK) {
            if (count == HISTORY_LIMIT) {
                memmove(order, order + 1, (count - 1) * sizeof(order[0]));
            } else {
                ++count;
            }
            order[count - 1] = slot;
            latest_id = record.id;
            ESP_LOGI("history", "Saved solve #%" PRIu64, record.id);
        }
        xSemaphoreGive(lock);
    }
}

esp_err_t history_init(void)
{
    esp_err_t err = nvs_flash_init_partition(PARTITION);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_open_from_partition(PARTITION, "timer", NVS_READWRITE, &store);
    if (err != ESP_OK) {
        return err;
    }
    for (unsigned i = 0; i < HISTORY_LIMIT; ++i) {
        order[i] = i;
        char key[16];
        slot_key(i, key);
        size_t size = sizeof(records[i]);
        err = nvs_get_blob(store, key, &records[i], &size);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            continue;
        }
        if (err != ESP_OK || size != sizeof(records[i]) || !records[i].id ||
            records[i].duration_us < 0) {
            return ESP_ERR_INVALID_STATE;
        }
        if (records[i].duration_us > 0) {
            ++count;
        }
        if (records[i].id > latest_id) {
            latest_id = records[i].id;
        }
    }
    qsort(order, HISTORY_LIMIT, sizeof(order[0]), compare_slots);
    boot_last_id = latest_id;
    lock = xSemaphoreCreateMutex();
    events = xQueueCreate(8, sizeof(solve_record_t));
    if (!lock || !events ||
        xTaskCreate(history_task, "history", 4096, NULL, 3, NULL) != pdPASS) {
        if (lock) {
            vSemaphoreDelete(lock);
            lock = NULL;
        }
        if (events) {
            vQueueDelete(events);
            events = NULL;
        }
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI("history", "Loaded %u solves", count);
    return ESP_OK;
}

void history_submit(int64_t start_us, int64_t duration_us)
{
    if (duration_us <= MIN_DURATION_US || !events) {
        return;
    }
    solve_record_t record = {
        .start_us = atomic_load(&synced) ? epoch_offset() + start_us : -start_us,
        .duration_us = duration_us,
    };
    if (xQueueSend(events, &record, 0) != pdTRUE) {
        ESP_LOGE("history", "Save queue full");
    }
}

void history_clock_synced(void)
{
    if (!atomic_exchange(&synced, true) && events) {
        solve_record_t update = {0};
        xQueueSend(events, &update, 0);
    }
}

esp_err_t history_remove(uint64_t id)
{
    if (!events) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_NOT_FOUND;
    for (unsigned i = 0; i < count; ++i) {
        unsigned slot = order[i];
        if (records[slot].id != id) {
            continue;
        }
        // Persist only the ID so a stale browser cannot delete a future solve.
        err = persist(slot, (solve_record_t){.id = id});
        if (err == ESP_OK) {
            memmove(order + i, order + i + 1, (count - i - 1) * sizeof(order[0]));
            order[--count] = slot;
        }
        break;
    }
    xSemaphoreGive(lock);
    return err;
}

esp_err_t history_read(unsigned page, history_page_t *result)
{
    if (!events) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    result->total = count;
    result->length = 0;
    for (unsigned i = page * HISTORY_PAGE_SIZE;
         i < count && result->length < HISTORY_PAGE_SIZE; ++i) {
        unsigned slot = order[count - 1 - i];
        result->rows[result->length++] = records[slot];
    }
    esp_err_t err = storage_error;
    xSemaphoreGive(lock);
    return err;
}
