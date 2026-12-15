#include "network.h"

#include <errno.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_app_desc.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_mac.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "history.h"
#include "ota.h"

#if __has_include("wifi_local.h")
#include "wifi_local.h"
#endif


static const char *TAG = "network";
#if defined(TIMER_WIFI_SSID) && defined(TIMER_WIFI_PASSWORD)
static esp_netif_t *station;
static esp_timer_handle_t reconnect_timer;
static atomic_bool clock_ready;
static httpd_handle_t server;
static uint32_t boot_id;

// The sampling task only copies state. Network I/O runs in the HTTP task.
static portMUX_TYPE timer_lock = portMUX_INITIALIZER_UNLOCKED;
static solve_timer_t live_timer;
static uint8_t live_pads;

void network_timer_update(const solve_timer_t *timer, uint8_t pads)
{
    portENTER_CRITICAL(&timer_lock);
    live_timer = *timer;
    live_pads = pads;
    portEXIT_CRITICAL(&timer_lock);
}

static esp_err_t timer_handler(httpd_req_t *request)
{
    static const char *const states[] = {
        [TIMER_IDLE] = "idle",
        [TIMER_HOLDING] = "holding",
        [TIMER_READY] = "ready",
        [TIMER_RUNNING] = "running",
        [TIMER_STOPPED] = "stopped",
    };
    portENTER_CRITICAL(&timer_lock);
    solve_timer_t timer = live_timer;
    uint8_t pads = live_pads;
    portEXIT_CRITICAL(&timer_lock);

    int64_t now_us = esp_timer_get_time();
    int64_t elapsed_us = timer.state == TIMER_RUNNING ? now_us - timer.start_us : timer.elapsed_us;
    char json[192];
    snprintf(json, sizeof(json),
             "{\"bootId\":%" PRIu32 ",\"state\":\"%s\",\"pads\":%u,"
             "\"startUs\":%" PRId64 ",\"elapsedUs\":%" PRId64 "}",
             boot_id, states[timer.state], pads, timer.start_us, elapsed_us);
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_sendstr(request, json);
}

static esp_err_t index_handler(httpd_req_t *request)
{
    extern const char index_html[] asm("_binary_index_html_start");
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_sendstr(request, index_html);
}

static esp_err_t status_handler(httpd_req_t *request)
{
    unsigned page = 0;
    char query[32];
    if (httpd_req_get_url_query_len(request)) {
        char number[12];
        if (httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK ||
            httpd_query_key_value(query, "page", number, sizeof(number)) != ESP_OK) {
            return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid page");
        }
        char *end;
        unsigned long value = strtoul(number, &end, 10);
        if (end == number || *end || value >= HISTORY_LIMIT / HISTORY_PAGE_SIZE) {
            return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid page");
        }
        page = value;
    }

    history_page_t history = {0};
    esp_err_t storage = history_read(page, &history);
    esp_netif_ip_info_t ip = {0};
    esp_netif_get_ip_info(station, &ip);
    wifi_ap_record_t ap = {0};
    esp_wifi_sta_get_ap_info(&ap);
    uint8_t mac[6] = {0};
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    char buf[512];
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    int length = snprintf(buf, sizeof(buf),
        "{\"bootId\":%" PRIu32 ",\"chip\":\"ESP32-S3\",\"firmware\":\"%.32s\",\"ip\":\"" IPSTR "\","
        "\"mac\":\"" MACSTR "\",\"rssi\":%d,\"uptime\":%" PRId64 ","
        "\"epoch\":%lld,\"storage\":\"%s\",\"count\":%u,\"limit\":%u,"
        "\"page\":%u,\"pageSize\":%u,\"records\":[",
        boot_id, esp_app_get_description()->version, IP2STR(&ip.ip), MAC2STR(mac), ap.rssi,
        esp_timer_get_time() / 1000000, atomic_load(&clock_ready) ? (long long)time(NULL) : 0,
        esp_err_to_name(storage), history.total, HISTORY_LIMIT, page, HISTORY_PAGE_SIZE);
    if (length < 0 || length >= sizeof(buf)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Status too long");
    }
    ESP_RETURN_ON_ERROR(httpd_resp_send_chunk(request, buf, length), TAG, "Status send");
    for (unsigned i = 0; i < history.length; ++i) {
        const solve_record_t *row = &history.rows[i];
        length = snprintf(buf, sizeof(buf),
            "%s{\"id\":%" PRIu64 ",\"startMs\":%" PRId64 ",\"durationUs\":%" PRId64 "}",
            i ? "," : "", row->id, row->start_us > 0 ? row->start_us / 1000 : 0,
            row->duration_us);
        ESP_RETURN_ON_ERROR(httpd_resp_send_chunk(request, buf, length), TAG, "Record send");
    }
    ESP_RETURN_ON_ERROR(httpd_resp_sendstr_chunk(request, "]}"), TAG, "End of records");
    return httpd_resp_send_chunk(request, NULL, 0);
}

static esp_err_t remove_handler(httpd_req_t *request)
{
    char query[32];
    if (request->content_len || httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK ||
        strncmp(query, "id=", 3) || query[3] < '1' || query[3] > '9') {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Expected a solve ID");
    }
    errno = 0;
    char *end;
    uint64_t id = strtoull(query + 3, &end, 10);
    if (errno == ERANGE || *end) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid solve ID");
    }
    esp_err_t err = history_remove(id);
    if (err == ESP_ERR_NOT_FOUND) {
        return httpd_resp_send_err(request, HTTPD_404_NOT_FOUND, "Solve already removed");
    }
    if (err != ESP_OK) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not save deletion");
    }
    httpd_resp_set_status(request, "204 No Content");
    return httpd_resp_send(request, NULL, 0);
}

static esp_err_t start_server(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_open_sockets = 4;
    config.lru_purge_enable = true;
    const httpd_uri_t index = {.uri = "/", .method = HTTP_GET, .handler = index_handler};
    const httpd_uri_t timer = {.uri = "/api/timer", .method = HTTP_GET, .handler = timer_handler};
    const httpd_uri_t status = {.uri = "/api/status", .method = HTTP_GET, .handler = status_handler};
    const httpd_uri_t remove = {.uri = "/api/records", .method = HTTP_DELETE, .handler = remove_handler};
    const httpd_uri_t ota = {.uri = "/api/ota", .method = HTTP_POST, .handler = ota_http_upload};
    ESP_RETURN_ON_ERROR(httpd_start(&server, &config), TAG, "HTTP startup");
    esp_err_t err = httpd_register_uri_handler(server, &index);
    if (err == ESP_OK) {
        err = httpd_register_uri_handler(server, &timer);
    }
    if (err == ESP_OK) {
        err = httpd_register_uri_handler(server, &status);
    }
    if (err == ESP_OK) {
        err = httpd_register_uri_handler(server, &remove);
    }
    if (err == ESP_OK) {
        err = httpd_register_uri_handler(server, &ota);
    }
    if (err != ESP_OK) {
        httpd_stop(server);
        server = NULL;
    }
    return err;
}

static void time_synced(struct timeval *now)
{
    history_clock_synced();
    atomic_store(&clock_ready, true);
    ESP_LOGI(TAG, "SNTP synchronized: %lld", (long long)now->tv_sec);
}

static void connect_station(void *arg)
{
    if (esp_wifi_connect() != ESP_OK) {
        esp_timer_start_once(reconnect_timer, 5000000);
    }
}

static void network_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        connect_station(NULL);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = data;
        ESP_LOGW(TAG, "Wi-Fi disconnected (%u), retrying", event->reason);
        esp_timer_start_once(reconnect_timer, 5000000);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        esp_timer_stop(reconnect_timer);
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_sntp_start());
        if (!server) {
            ESP_ERROR_CHECK_WITHOUT_ABORT(start_server());
        }
        if (server) {
            ESP_LOGI(TAG, "Cube Timer at http://" IPSTR "/", IP2STR(&event->ip_info.ip));
        }
    }
}

esp_err_t network_start(void)
{
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "TCP/IP init");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG, "Event loop");
    station = esp_netif_create_default_wifi_sta();
    if (!station) {
        return ESP_ERR_NO_MEM;
    }
    ESP_RETURN_ON_ERROR(esp_netif_set_hostname(station, "cubetimer"), TAG, "Hostname");
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), TAG, "Wi-Fi init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "Wi-Fi storage");
    esp_timer_create_args_t retry = {.callback = connect_station, .name = "wifi_retry"};
    ESP_RETURN_ON_ERROR(esp_timer_create(&retry, &reconnect_timer), TAG, "Retry timer");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                        network_event, NULL), TAG, "Wi-Fi events");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                        network_event, NULL), TAG, "IP events");
#if CONFIG_LWIP_SNTP_MAX_SERVERS >= 3
    esp_sntp_config_t clock = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(3,
        ESP_SNTP_SERVER_LIST("time.google.com", "time.cloudflare.com", "pool.ntp.org"));
#else
    esp_sntp_config_t clock = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
#endif
    clock.start = false;
    clock.wait_for_sync = false;
    clock.sync_cb = time_synced;
    ESP_RETURN_ON_ERROR(esp_netif_sntp_init(&clock), TAG, "Network clock");
    wifi_config_t wifi = {.sta = {
        .ssid = TIMER_WIFI_SSID,
        .password = TIMER_WIFI_PASSWORD,
        .threshold.authmode = WIFI_AUTH_WPA2_PSK,
    }};
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "Station mode");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &wifi), TAG, "Station config");
    boot_id = esp_random();
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "Wi-Fi startup");
    return ota_socket_start();
}
#else
void network_timer_update(const solve_timer_t *timer, uint8_t pads)
{
    (void)timer;
    (void)pads;
}

esp_err_t network_start(void)
{
    ESP_LOGW(TAG, "Wi-Fi disabled. Configure main/wifi_local.h to connect");
    return ESP_OK;
}
#endif
