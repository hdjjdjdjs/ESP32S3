#include <stdio.h>

/* esp api */
#include "esp_log.h"
#include "nvs_flash.h"

/* freertos api */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "drv_led.h"
#include "drv_ble.h"

static void nvs_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE("NVS_INIT", "failed to initialize nvs flash, error code: %d ", ret);
        return;
    }
}

void app_main(void)
{
    led_init();
    nvs_init();
    drv_ble_init();
    while(1)
    {
        led_on();
        vTaskDelay(pdMS_TO_TICKS(500));
        led_off();
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
