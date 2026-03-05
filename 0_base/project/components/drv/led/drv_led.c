#include "drv_led.h"
#include "driver/gpio.h"
#include "esp_log.h"

#define LED_GPIO GPIO_NUM_1

void led_init(void)
{
    gpio_config_t gpio_config_structure = {
        .pin_bit_mask = 1ull << LED_GPIO,
        .intr_type = GPIO_INTR_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .mode = GPIO_MODE_INPUT_OUTPUT,
    };

    esp_err_t ret = gpio_config(&gpio_config_structure);

    if(ret == ESP_OK)
    {
        gpio_set_level(LED_GPIO, 1);
    }
}

void led_on(void)
{
    gpio_set_level(LED_GPIO, 0);
}

void led_off(void)
{
    gpio_set_level(LED_GPIO, 1);
}