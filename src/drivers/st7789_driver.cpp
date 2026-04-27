#include "st7789_driver.h"

#include "config.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static void st7789_send_cmd(spi_device_handle_t spi, uint8_t cmd)
{
    gpio_set_level((gpio_num_t)CFG_PIN_DC, 0);
        spi_transaction_t t = {};
        t.length = 8;
        t.tx_buffer = &cmd;
        t.user = (void*)0;
    spi_device_transmit(spi, &t);
}

static void st7789_send_data(spi_device_handle_t spi, const uint8_t *data, int len)
{
    gpio_set_level((gpio_num_t)CFG_PIN_DC, 1);
        spi_transaction_t t = {};
        t.length = (size_t)len * 8;
        t.tx_buffer = data;
        t.user = (void*)1;
    spi_device_transmit(spi, &t);
}

void st7789_driver_backlight(bool on)
{
    gpio_set_direction((gpio_num_t)CFG_PIN_BL, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)CFG_PIN_BL, on ? 1 : 0);
}

esp_err_t st7789_driver_init(spi_device_handle_t *out_spi)
{
    if (!out_spi) {
        return ESP_ERR_INVALID_ARG;
    }

    gpio_set_direction((gpio_num_t)CFG_PIN_DC, GPIO_MODE_OUTPUT);
    gpio_set_direction((gpio_num_t)CFG_PIN_RST, GPIO_MODE_OUTPUT);

    st7789_driver_backlight(true);

        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = CFG_PIN_MOSI;
        buscfg.miso_io_num = -1;
        buscfg.sclk_io_num = CFG_PIN_CLK;
        buscfg.quadwp_io_num = -1;
        buscfg.quadhd_io_num = -1;
        buscfg.max_transfer_sz = CFG_CHUNK_SIZE;

    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO), "st7789", "spi_bus_initialize failed");

        spi_device_interface_config_t devcfg = {};
        devcfg.clock_speed_hz = 26600000;
        devcfg.mode = 3;
        devcfg.spics_io_num = -1;
        devcfg.queue_size = CFG_PIPELINE_DEPTH;
        devcfg.flags = SPI_DEVICE_HALFDUPLEX;

    ESP_RETURN_ON_ERROR(spi_bus_add_device(SPI2_HOST, &devcfg, out_spi), "st7789", "spi_bus_add_device failed");

    gpio_set_level((gpio_num_t)CFG_PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level((gpio_num_t)CFG_PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(100));

    uint8_t madctl = 0x60;  // Rotacion 90 grados a la derecha (MV=1, MX=1)
    st7789_send_cmd(*out_spi, 0x36);
    st7789_send_data(*out_spi, &madctl, 1);

    uint8_t colmod = 0x05;
    st7789_send_cmd(*out_spi, 0x3A);
    st7789_send_data(*out_spi, &colmod, 1);

    st7789_send_cmd(*out_spi, 0x21);
    st7789_send_cmd(*out_spi, 0x11);
    vTaskDelay(pdMS_TO_TICKS(120));
    st7789_send_cmd(*out_spi, 0x29);

    return ESP_OK;
}

void st7789_driver_set_window(spi_device_handle_t spi, int x0, int y0, int x1, int y1)
{
    uint8_t data[4];

    st7789_send_cmd(spi, 0x2A);
    data[0] = (uint8_t)(x0 >> 8);
    data[1] = (uint8_t)(x0);
    data[2] = (uint8_t)(x1 >> 8);
    data[3] = (uint8_t)(x1);
    st7789_send_data(spi, data, 4);

    st7789_send_cmd(spi, 0x2B);
    data[0] = (uint8_t)(y0 >> 8);
    data[1] = (uint8_t)(y0);
    data[2] = (uint8_t)(y1 >> 8);
    data[3] = (uint8_t)(y1);
    st7789_send_data(spi, data, 4);

    st7789_send_cmd(spi, 0x2C);
}

esp_err_t st7789_driver_write_bytes(spi_device_handle_t spi, const uint8_t *data, size_t len_bytes)
{
    gpio_set_level((gpio_num_t)CFG_PIN_DC, 1);

        spi_transaction_t t = {};
        t.length = (uint32_t)(len_bytes * 8);
        t.tx_buffer = data;
        t.user = (void*)1;

    return spi_device_transmit(spi, &t);
}
