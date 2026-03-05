#include "drv_ble.h"

/* esp api */
#include "esp_log.h"

/* NimBLE stack APIs */
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/ble.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

/* NimBLE GAP APIs */
#include "services/gap/ble_svc_gap.h"

/* defines */
#define TAG "DRV_BLE"
#define BLE_GAP_APPEARANCE_GENERIC_TAG 0x0340

static const char *deviceName = "ESP32S3";
static uint8_t deviceAddr[6];
static uint8_t addrType;

/* function */
static int ble_gap_init(void);
static void ble_start_adv(void);


/* GAP event callback */
static int ble_gap_event_cb(struct ble_gap_event *event,void *arg)
{
    int rc = 0;
    struct ble_gap_conn_desc desc;// connect descriptor
    switch(event->type)
    {
        case BLE_GAP_EVENT_CONNECT:
            ESP_LOGI(TAG, "connection %s,status %d", event->connect.status == 0 ? "established" : "failed", event->connect.status);
            rc = ble_gap_conn_find(event->connect.conn_handle, &desc);
            if(rc != 0)
            {
                ESP_LOGE(TAG, "Failed to find connection by handle,error code: %d", rc);
                return rc;
            }
            ESP_LOGI(TAG, "Peer Address: %02X:%02X:%02X:%02X:%02X:%02X",
                     desc.peer_id_addr.val[0], desc.peer_id_addr.val[1], desc.peer_id_addr.val[2],
                     desc.peer_id_addr.val[3], desc.peer_id_addr.val[4], desc.peer_id_addr.val[5]);
            return 0;
        case BLE_GAP_EVENT_DISCONNECT:
            ESP_LOGI(TAG, "disconnect,reason: %d", event->disconnect.reason);
            /* start advertising */
            ble_start_adv();
            return 0;
        case BLE_GAP_EVENT_CONN_UPDATE:
            ESP_LOGI(TAG, "connect update,status: %d", event->conn_update.status);
            return 0;
        case BLE_GAP_EVENT_MTU:
            ESP_LOGI(TAG, "MTU Updata Event,connect handle: %d MTU: %d",
                     event->mtu.conn_handle, event->mtu.value);
            return 0;
    }
    return 0;
}

// 协议栈同步后的回调
static void ble_on_sync(void) {
    // 自动确定地址类型
    ble_hs_id_infer_auto(0, &addrType);
    ble_hs_id_copy_addr(addrType, deviceAddr, NULL);
    ESP_LOGI(TAG, "Device Addr: %02X:%02X:%02X:%02X:%02X:%02X",
             deviceAddr[0], deviceAddr[1], deviceAddr[2], deviceAddr[3], deviceAddr[4], deviceAddr[5]);
    // 开始设备发现流程
    ble_start_adv();
}

/* GAP service 在蓝牙协议栈中，GAP 是所有 BLE 设备必须具备的基础服务，它的 UUID 固定为 0x1800。*/
static int ble_gap_init(void)
{
    int rc = 0;
    /* initialize GAP service */
    ble_svc_gap_init();

    /* set GAP device name */
    rc = ble_svc_gap_device_name_set(deviceName);
    if(rc != 0)
    {
        ESP_LOGE(TAG, "Failed to set device name to %s,error code: %d", deviceName, rc);
        return rc;
    }

    /* set GAP device apperance */
    rc = ble_svc_gap_device_appearance_set(BLE_GAP_APPEARANCE_GENERIC_TAG);
    if(rc != 0)
    {
        ESP_LOGE(TAG, "Failed to set device apperance,error code: %d", rc);
        return rc;
    }  
    return rc;
}

/* start advertisment */
static void ble_start_adv(void)
{
    struct ble_gap_adv_params advParams = {0};
    struct ble_hs_adv_fields fields = {0};
    
    /* set advertising flags */
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    /* set device name */
    fields.name = (uint8_t *)deviceName;
    fields.name_len = strlen(deviceName);
    fields.name_is_complete = 1;

    /* set device apperance */
    fields.appearance = BLE_GAP_APPEARANCE_GENERIC_TAG;
    fields.appearance_is_present = 1;

    /* set device le role */
    fields.le_role = 0;
    fields.le_role_is_present = 1;

    /* set advertisement fields */
    int rc = ble_gap_adv_set_fields(&fields);
    if(rc != 0)
    {
        ESP_LOGE(TAG, "Failed to set advertiement fields,error code: %d", rc);
        return;
    }

    /* 配置广播参数 */
    advParams.conn_mode = BLE_GAP_CONN_MODE_UND;
    advParams.disc_mode = BLE_GAP_DISC_MODE_GEN;

    /* set advertise interval */
    advParams.itvl_min = BLE_GAP_CONN_ITVL_MS(500);
    advParams.itvl_max = BLE_GAP_CONN_ITVL_MS(510);

    rc = ble_gap_adv_start(addrType, NULL, BLE_HS_FOREVER, &advParams, ble_gap_event_cb, NULL);
    if(rc != 0)
    {
        ESP_LOGE(TAG, "Failed to set advertise params,error code: %d", rc);
        return;
    }
}

// 协议栈运行任务
static void ble_host_task(void *param) 
{
    ESP_LOGI(TAG, "NimBLE stack start");
    nimble_port_run(); // 阻塞
    nimble_port_freertos_deinit();
}


void drv_ble_init(void)
{
    esp_err_t ret;
    int rc = 0;
    /* NimBLE host stack initialization */
    ret = nimble_port_init();
    if (ret != ESP_OK) 
    {
        ESP_LOGE(TAG, "failed to initialize nimble stack, error code: %d ",
                ret);
        return;
    }

    /* gap service initialization */
    rc = ble_gap_init();
    if(rc != 0)
    {
        ESP_LOGE(TAG, "Failed to initialize GAP service,error code: %d", rc);
        return;
    }

    ble_hs_cfg.sync_cb = ble_on_sync;

    /* 启动freertos 任务运行蓝牙协议栈 */
    nimble_port_freertos_init(ble_host_task);
}