#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef enum {
  COMM_TRANSPORT_IDLE = 0,
  COMM_TRANSPORT_USB,
  COMM_TRANSPORT_BLE,
} communication_transport_t;

typedef struct {
  bool ready;
  bool ble_ready;
  bool usb_connected;
  bool ble_pairing_enabled;
  bool ble_retry_active;
  int64_t ble_retry_start_us;
  communication_transport_t transport;
} communication_model_t;

esp_err_t communication_model_init(communication_model_t *model);
void communication_model_process(communication_model_t *model);
void communication_model_request_retry(communication_model_t *model);
bool communication_model_is_ready(const communication_model_t *model);
bool communication_model_is_connected(const communication_model_t *model);
bool communication_model_is_pairing_enabled(const communication_model_t *model);
communication_transport_t
communication_model_get_transport(const communication_model_t *model);
esp_err_t communication_model_toggle_pairing(communication_model_t *model);
esp_err_t communication_model_send_scroll(communication_model_t *model,
                                          int8_t wheel);
esp_err_t communication_model_send_consumer(communication_model_t *model,
                                            uint16_t usage);
esp_err_t communication_model_send_key(communication_model_t *model,
                                       uint8_t keycode, uint8_t modifier);
esp_err_t communication_model_toggle_ble_connection(communication_model_t *model);
const char *communication_model_connected_device_label(
    const communication_model_t *model);
