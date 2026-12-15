#include "ota.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "psa/crypto.h"

#define OTA_PORT 3232
#define BLOCK_SIZE 2048
#define TAG_SIZE 16
#define TRANSFER_LIMIT_US (180LL * 1000000)
#ifdef CONFIG_CUBE_TIMER_FOUR_ELECTRODES
#define PACKAGE_MAGIC "CTC1"
#else
#define PACKAGE_MAGIC "CTB1"
#endif

typedef struct {
    char magic[4];
    uint32_t size_be;
    uint8_t prefix[8];
} package_header_t;

typedef struct {
    httpd_req_t *request;
    int socket;
    int64_t deadline;
} source_t;

typedef struct {
    uint8_t encrypted[BLOCK_SIZE + TAG_SIZE];
    uint8_t plaintext[BLOCK_SIZE];
} buffers_t;

enum { AVAILABLE, TIMING, INSTALLING };
static atomic_int activity;
static const char *TAG = "ota";

bool ota_allow_timing(bool idle)
{
    int expected = idle ? TIMING : AVAILABLE;
    int next = idle ? AVAILABLE : TIMING;
    atomic_compare_exchange_strong(&activity, &expected, next);
    return expected != INSTALLING;
}

void ota_boot_check(bool healthy)
{
    esp_ota_img_states_t state;
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
        if (healthy) {
            ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
            ESP_LOGI(TAG, "Confirmed %s", running->label);
        } else {
            ESP_LOGE(TAG, "Startup failed, rolling back");
            ESP_ERROR_CHECK_WITHOUT_ABORT(esp_ota_mark_app_invalid_rollback_and_reboot());
        }
    }
}

static bool read_all(source_t *source, void *dest, size_t length)
{
    uint8_t *cursor = dest;
    while (length) {
        if (esp_timer_get_time() > source->deadline) {
            return false;
        }
        int received = source->request
            ? httpd_req_recv(source->request, (char *)cursor, length)
            : recv(source->socket, cursor, length, 0);
        if (received <= 0) {
            return false;
        }
        cursor += received;
        length -= received;
    }
    return true;
}

static bool timer_image(const uint8_t *data)
{
    esp_image_header_t header;
    esp_app_desc_t description;
    memcpy(&header, data, sizeof(header));
    memcpy(&description, data + sizeof(header) + sizeof(esp_image_segment_header_t),
           sizeof(description));
    return header.magic == ESP_IMAGE_HEADER_MAGIC && header.chip_id == ESP_CHIP_ID_ESP32S3 &&
           description.magic_word == ESP_APP_DESC_MAGIC_WORD &&
           strncmp(description.project_name, esp_app_get_description()->project_name,
                   sizeof(description.project_name)) == 0;
}

static const char *install(source_t *source, size_t length)
{
    package_header_t header;
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    if (!target || length < sizeof(header) || !read_all(source, &header, sizeof(header))) {
        return "Missing update header";
    }
    uint32_t size = ntohl(header.size_be);
    if (memcmp(header.magic, PACKAGE_MAGIC, 4) || size < 288 || size > target->size ||
        length != sizeof(header) + size + ((size + BLOCK_SIZE - 1) / BLOCK_SIZE) * TAG_SIZE) {
        return "Invalid package size or board type";
    }

    extern const uint8_t secret[] asm("_binary_ota_key_start");
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_AES);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attributes, PSA_ALG_GCM);
    psa_key_id_t key;
    if (psa_crypto_init() != PSA_SUCCESS ||
        psa_import_key(&attributes, secret, 32, &key) != PSA_SUCCESS) {
        return "Update key unavailable";
    }

    esp_ota_handle_t handle = 0;
    bool writing = false;
    bool claimed = false;
    buffers_t *buffers = malloc(sizeof(*buffers));
    const char *error = "Insufficient memory";
    if (!buffers) {
        goto finish;
    }
    for (uint32_t offset = 0; offset < size; offset += BLOCK_SIZE) {
        size_t block = size - offset;
        if (block > BLOCK_SIZE) {
            block = BLOCK_SIZE;
        }
        if (!read_all(source, buffers->encrypted, block + TAG_SIZE)) {
            error = "Transfer interrupted";
            goto finish;
        }
        uint8_t nonce[12];
        uint32_t index = htonl(offset / BLOCK_SIZE);
        memcpy(nonce, header.prefix, sizeof(header.prefix));
        memcpy(nonce + sizeof(header.prefix), &index, sizeof(index));
        size_t decoded;
        psa_status_t status = psa_aead_decrypt(key, PSA_ALG_GCM, nonce, sizeof(nonce),
            (const uint8_t *)&header, sizeof(header), buffers->encrypted, block + TAG_SIZE,
            buffers->plaintext, sizeof(buffers->plaintext), &decoded);
        if (status != PSA_SUCCESS || decoded != block) {
            error = "Package authentication failed";
            goto finish;
        }
        if (!writing) {
            if (!timer_image(buffers->plaintext)) {
                error = "Wrong application";
                goto finish;
            }
            int expected = AVAILABLE;
            if (!atomic_compare_exchange_strong(&activity, &expected, INSTALLING)) {
                error = "Timer or updater busy";
                goto finish;
            }
            claimed = true;
            if (esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK) {
                error = "Cannot start update";
                goto finish;
            }
            writing = true;
        }
        if (esp_ota_write(handle, buffers->plaintext, block) != ESP_OK) {
            error = "Flash write failed";
            goto finish;
        }
    }
    writing = false;
    if (esp_ota_end(handle) != ESP_OK || esp_ota_set_boot_partition(target) != ESP_OK) {
        error = "Firmware verification failed";
        goto finish;
    }
    ESP_LOGI(TAG, "Verified %s, restarting", target->label);
    error = NULL;

finish:
    if (writing) {
        esp_ota_abort(handle);
    }
    if (claimed && error) {
        atomic_store(&activity, AVAILABLE);
    }
    free(buffers);
    psa_destroy_key(key);
    return error;
}

static void restart_after_reply(void)
{
    vTaskDelay(pdMS_TO_TICKS(750));
    esp_restart();
}

esp_err_t ota_http_upload(httpd_req_t *request)
{
    source_t source = {.request = request, .deadline = esp_timer_get_time() + TRANSFER_LIMIT_US};
    const char *error = install(&source, request->content_len);
    if (error) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, error);
        return ESP_FAIL; // Close the connection if the body was only partly consumed.
    }
    httpd_resp_sendstr(request, "OK");
    restart_after_reply();
    return ESP_OK;
}

static void socket_task(void *arg)
{
    int listener = (int)(intptr_t)arg;
    for (;;) {
        int client = accept(listener, NULL, NULL);
        if (client < 0) {
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        struct timeval timeout = {.tv_sec = 10};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        source_t source = {.socket = client, .deadline = esp_timer_get_time() + TRANSFER_LIMIT_US};
        uint32_t size_be;
        const char *error = read_all(&source, &size_be, sizeof(size_be))
            ? install(&source, ntohl(size_be)) : "Missing length";
        const char *reply = error ? error : "OK\n";
        send(client, reply, strlen(reply), 0);
        close(client);
        if (!error) {
            restart_after_reply();
        }
    }
}

esp_err_t ota_socket_start(void)
{
    int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener < 0) {
        return ESP_FAIL;
    }
    struct sockaddr_in address = {
        .sin_family = AF_INET, .sin_port = htons(OTA_PORT), .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(listener, 1) != 0 ||
        xTaskCreate(socket_task, "ota_tcp", 6144, (void *)(intptr_t)listener, 4, NULL) != pdPASS) {
        close(listener);
        return ESP_FAIL;
    }
    return ESP_OK;
}
