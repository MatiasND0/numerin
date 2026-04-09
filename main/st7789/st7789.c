#include "st7789.h"
#include "driver/gpio.h"
#include "freertos/task.h"

#if CONFIG_IDF_TARGET_ESP32S3
#define PIN_DC   10
#define PIN_RST  9
#else
#define PIN_DC   2
#define PIN_RST  5
#endif

static void send_cmd(spi_device_handle_t spi, uint8_t cmd)
{
	gpio_set_level(PIN_DC, 0);
	spi_transaction_t t = {
		.length = 8,
		.tx_buffer = &cmd,
	};
	spi_device_transmit(spi, &t);
}

static void send_data(spi_device_handle_t spi, const uint8_t *data, int len)
{
	gpio_set_level(PIN_DC, 1);
	spi_transaction_t t = {
		.length = len * 8,
		.tx_buffer = data,
	};
	spi_device_transmit(spi, &t);
}

void st7789_init(spi_device_handle_t spi)
{
	gpio_set_direction(PIN_DC, GPIO_MODE_OUTPUT);
	gpio_set_direction(PIN_RST, GPIO_MODE_OUTPUT);

	gpio_set_level(PIN_RST, 0);
	vTaskDelay(pdMS_TO_TICKS(100));
	gpio_set_level(PIN_RST, 1);
	vTaskDelay(pdMS_TO_TICKS(100));

	// Memory Data Access Control
	// RGB color order (BGR bit cleared)
	uint8_t madctl = 0x00;
	send_cmd(spi, 0x36);
	send_data(spi, &madctl, 1);

	// Interface Pixel Format: 16-bit/pixel
	uint8_t colmod = 0x05;
	send_cmd(spi, 0x3A);
	send_data(spi, &colmod, 1);

	// Enable display inversion (panel-specific: user-validated correct colors)
	send_cmd(spi, 0x21);

	send_cmd(spi, 0x11); /* Sleep out */
	vTaskDelay(pdMS_TO_TICKS(120));

	send_cmd(spi, 0x29); /* Display on */
}

void st7789_set_window(spi_device_handle_t spi, int x0, int y0, int x1, int y1)
{
	uint8_t data[4];

	send_cmd(spi, 0x2A);
	data[0] = x0 >> 8;
	data[1] = x0;
	data[2] = x1 >> 8;
	data[3] = x1;
	send_data(spi, data, 4);

	send_cmd(spi, 0x2B);
	data[0] = y0 >> 8;
	data[1] = y0;
	data[2] = y1 >> 8;
	data[3] = y1;
	send_data(spi, data, 4);

	send_cmd(spi, 0x2C);
}

void st7789_send_color(spi_device_handle_t spi, const uint16_t *data, int len)
{
	gpio_set_level(PIN_DC, 1);

	spi_transaction_t t = {
		.length = len * 16,
		.tx_buffer = data,
	};
	spi_device_transmit(spi, &t);
}
