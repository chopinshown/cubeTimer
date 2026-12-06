#include "ble.h"

#include <stdatomic.h>
#include "esp_log.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "host/util/util.h"

static const ble_uuid128_t service_uuid =
    BLE_UUID128_INIT(0xdf, 0x2d, 0x5b, 0x0c, 0x73, 0x04, 0xd5, 0x98,
                     0xbf, 0x45, 0x40, 0xed, 0xe2, 0x96, 0x8c, 0x07);
static const ble_uuid128_t result_uuid =
    BLE_UUID128_INIT(0xca, 0x5d, 0x5c, 0x0f, 0x81, 0x04, 0x95, 0x8d,
                     0xd6, 0x48, 0x4a, 0xc8, 0x67, 0x95, 0xb7, 0x5c);
static uint16_t result_handle;
static uint8_t own_addr_type;
static _Atomic uint32_t latest_ms = UINT32_MAX;
static atomic_bool host_synced;

static int read_result(uint16_t conn_handle, uint16_t attr_handle,
                       struct ble_gatt_access_ctxt *context, void *arg)
{
    uint32_t value = atomic_load(&latest_ms);
    const uint8_t payload[] = {value, value >> 8, value >> 16, value >> 24};
    return os_mbuf_append(context->om, payload, sizeof(payload)) == 0
           ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static const struct ble_gatt_svc_def services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &service_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &result_uuid.u,
                .access_cb = read_result,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &result_handle,
            },
            {0},
        },
    },
    {0},
};

static void advertise(void);

static int gap_event(struct ble_gap_event *event, void *arg)
{
    if (event->type == BLE_GAP_EVENT_DISCONNECT ||
        event->type == BLE_GAP_EVENT_ADV_COMPLETE ||
        (event->type == BLE_GAP_EVENT_CONNECT && event->connect.status != 0)) {
        advertise();
    }
    return 0;
}

static void advertise(void)
{
    static const uint8_t name[] = "CubeTimer";
    struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids128 = &service_uuid,
        .num_uuids128 = 1,
        .uuids128_is_complete = 1,
    };
    struct ble_hs_adv_fields response = {
        .name = name,
        .name_len = sizeof(name) - 1,
        .name_is_complete = 1,
    };
    struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc == 0) {
        rc = ble_gap_adv_rsp_set_fields(&response);
    }
    if (rc == 0) {
        rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &params, gap_event, NULL);
    }
    if (rc != 0) {
        ESP_LOGW("ble", "Advertising failed (%d)", rc);
    }
}

static void host_reset(int reason)
{
    atomic_store(&host_synced, false);
}

static void host_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc == 0) {
        rc = ble_hs_id_infer_auto(0, &own_addr_type);
    }
    if (rc != 0) {
        ESP_LOGW("ble", "Address setup failed (%d)", rc);
        return;
    }
    atomic_store(&host_synced, true);
    advertise();
}

static void host_task(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t solve_ble_start(void)
{
    esp_err_t result = nvs_flash_init();
    if (result != ESP_OK) {
        return result;
    }
    result = nimble_port_init();
    if (result != ESP_OK) {
        return result;
    }

    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_svc_gap_device_name_set("CubeTimer") != 0 ||
        ble_gatts_count_cfg(services) != 0 ||
        ble_gatts_add_svcs(services) != 0) {
        return ESP_FAIL;
    }
    ble_hs_cfg.sync_cb = host_sync;
    ble_hs_cfg.reset_cb = host_reset;
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

void solve_ble_publish(uint32_t milliseconds)
{
    atomic_store(&latest_ms, milliseconds);
    if (atomic_load(&host_synced)) {
        ble_gatts_chr_updated(result_handle);
    }
}
