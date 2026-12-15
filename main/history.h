#pragma once

#include <stdint.h>
#include "esp_err.h"

#define HISTORY_LIMIT 1000
#define HISTORY_PAGE_SIZE 25

typedef struct {
    uint64_t id;
    int64_t start_us;
    int64_t duration_us;
} solve_record_t;

typedef struct {
    unsigned total;
    unsigned length;
    solve_record_t rows[HISTORY_PAGE_SIZE];
} history_page_t;

esp_err_t history_init(void);
void history_submit(int64_t start_us, int64_t duration_us);
void history_clock_synced(void);
esp_err_t history_remove(uint64_t id);
esp_err_t history_read(unsigned page, history_page_t *result);
