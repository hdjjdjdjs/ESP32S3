#include "drv_ble.h"

/* esp api */
#include "esp_log.h"
#include "esp_random.h"
/* NimBLE stack APIs */
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/ble.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

/* NimBLE GAP GATT APIs */
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

/* defines */
#define TAG "DRV_BLE"
#define BLE_GAP_APPEARANCE_GENERIC_TAG 0x0340

static const char *deviceName = "ESP32S3";
static uint8_t deviceAddr[6];
static uint8_t addrType;
/* connect handle */
uint16_t connHandle;
/* subscribe handle */
uint16_t subConnHandle;
uint16_t subAttrHandle;
bool isHeartRateSubscribed = false;
static TaskHandle_t heartRateIndicateTaskHandle = NULL;
/* initialize function */
static int ble_gap_init(void);
static void ble_start_adv(void);
static int ble_gatt_init(void);

/* callbacks */
static int ble_gap_event_cb(struct ble_gap_event *event, void *arg);
static void ble_on_sync(void);
static int hear_rate_character_acess_cbk(uint16_t conn_handle, uint16_t attr_handle,
                                         struct ble_gatt_access_ctxt *ctxt, void *arg);

/* GAP event callback */
static int ble_gap_event_cb(struct ble_gap_event *event,void *arg)
{
    int rc = 0;
    struct ble_gap_conn_desc desc;// connect descriptor
    switch(event->type)
    {
        case BLE_GAP_EVENT_CONNECT:
            ESP_LOGI(TAG, "connection %s,status %d", event->connect.status == 0 ? "established" : "failed", event->connect.status);
            ESP_LOGI(TAG, "connect handle: %d", event->connect.conn_handle);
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
        case BLE_GAP_EVENT_SUBSCRIBE:
            ESP_LOGI(TAG, "Subscribe Event,connect handle: %d,attribute handle: %d",
                     event->subscribe.conn_handle, event->subscribe.attr_handle);
            subConnHandle = event->subscribe.conn_handle;
            subAttrHandle = event->subscribe.attr_handle;
            if(event->subscribe.cur_indicate)
            {
                ESP_LOGI(TAG, "Heart Rate Subscribed");
                isHeartRateSubscribed = true;
            }
            else
            {
                ESP_LOGI(TAG, "Heart Rate Unsubscribed");
                isHeartRateSubscribed = false;
            }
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

/* character */
static const ble_uuid16_t heartRateSvcUUID = BLE_UUID16_INIT(0x180D);
static const ble_uuid16_t heartRateChrUUID = BLE_UUID16_INIT(0x2A37);
static uint16_t heartRateChrValueHandle;
static int hear_rate_character_acess_cbk(uint16_t conn_handle, uint16_t attr_handle,
                               struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    int rc = 0;
    switch(ctxt->op)
    {
        /* write character event */
        case BLE_GATT_ACCESS_OP_READ_CHR:
            if(conn_handle != BLE_HS_CONN_HANDLE_NONE)
            {
                ESP_LOGI(TAG, "character read,connect handle: %d,attribute handle: %d", conn_handle, attr_handle);
            }
            else
            {
                ESP_LOGI(TAG, "character read by nimble stack,attribute handle: %d", attr_handle);
            }
            /* verify attribute handle */
            if(attr_handle == heartRateChrValueHandle)
            {
                /* update access buffer value */
                uint8_t hrData[2] = {0x00, 0x00};
                hrData[1] = 60 + (esp_random() % 21);
                ESP_LOGI(TAG, "Current Heart Rate: %d", hrData[1]);
                rc = os_mbuf_append(ctxt->om, hrData, sizeof(hrData));
                return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
            }
            return rc;
        default:
            ESP_LOGI(TAG, "Unkown Event");
            return BLE_ATT_ERR_UNLIKELY;
    }
}
static const struct ble_gatt_svc_def gattServices[] = {
    /* Heart Rate Service */
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &(heartRateSvcUUID.u),
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = &(heartRateChrUUID.u),
                .access_cb = hear_rate_character_acess_cbk,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_INDICATE,
                .val_handle = &heartRateChrValueHandle,
            },
            {
                0,
            }
        }
    },
    {
        0,
    }
};


static int ble_gatt_init(void)
{
    int rc;

    /* GATT service initialization */
    ble_svc_gatt_init();

    /* Update GATT services counter */
    rc = ble_gatts_count_cfg(gattServices);
    if(rc != 0)
    {
        return rc;
    }

    rc = ble_gatts_add_svcs(gattServices);
    if(rc != 0)
    {
        return rc;
    }
    return rc;
}
// 协议栈运行任务
static void ble_host_task(void *param) 
{
    ESP_LOGI(TAG, "NimBLE stack start");
    nimble_port_run(); // 阻塞
    nimble_port_freertos_deinit();
}

/* heart rate indicate task */
static void heart_rate_indicate_task(void *arg)
{
    while(1)
    {
        if(isHeartRateSubscribed)
        {
            ble_gatts_indicate(subConnHandle, heartRateChrValueHandle);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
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

    /* GATT initialization */
    rc = ble_gatt_init();
    if(rc != 0)
    {
        ESP_LOGE(TAG, "Failed to initialize GATT service,error code: %d", rc);
        return;
    }

    ble_hs_cfg.sync_cb = ble_on_sync;

    xTaskCreate(heart_rate_indicate_task, "HeartRateTask", 4096, NULL, 6, &heartRateIndicateTaskHandle);
    /* 启动freertos 任务运行蓝牙协议栈 */
    nimble_port_freertos_init(ble_host_task);
}