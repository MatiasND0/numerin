#include "communication_model.h"

#include "bth_usb_driver.h"

#include "esp_timer.h"

static const int64_t BLE_RETRY_WINDOW_US = 60LL * 1000LL * 1000LL;

static void communication_model_set_pairing(communication_model_t *model,
                                            bool enabled) {
  if (!model || !model->ble_ready) {
    return;
  }

  if (model->ble_pairing_enabled == enabled) {
    return;
  }

  if (bth_usb_driver_set_pairing_enabled(enabled) == ESP_OK) {
    model->ble_pairing_enabled = enabled;
  }
}

esp_err_t communication_model_init(communication_model_t *model) {
  if (!model) {
    return ESP_ERR_INVALID_ARG;
  }

  model->ready = false;
  model->ble_ready = false;
  model->usb_connected = false;
  model->ble_pairing_enabled = false;
  model->ble_retry_active = false;
  model->ble_retry_start_us = 0;
  model->transport = COMM_TRANSPORT_IDLE;

  esp_err_t err = bth_usb_driver_init();
  model->ble_ready = (err == ESP_OK);

  if (model->ble_ready) {
    communication_model_set_pairing(model, false);
  }

  model->ready = model->ble_ready || bth_usb_driver_is_usb_connected();
  communication_model_process(model);
  return model->ble_ready ? ESP_OK : err;
}

void communication_model_request_retry(communication_model_t *model) {
  if (!model || !model->ble_ready) {
    return;
  }

  if (model->usb_connected) {
    return;
  }

  model->ble_retry_active = true;
  model->ble_retry_start_us = esp_timer_get_time();
  communication_model_set_pairing(model, true);
  model->transport = COMM_TRANSPORT_BLE;
}

void communication_model_process(communication_model_t *model) {
  if (!model) {
    return;
  }

  bool prev_usb_connected = model->usb_connected;
  model->usb_connected = bth_usb_driver_is_usb_connected();

  if (model->usb_connected) {
    model->ready = true;
    model->transport = COMM_TRANSPORT_USB;
    model->ble_retry_active = false;
    communication_model_set_pairing(model, false);
    return;
  }

  if (prev_usb_connected && !model->usb_connected) {
    communication_model_request_retry(model);
  }

  if (!model->ble_ready) {
    model->transport = COMM_TRANSPORT_IDLE;
    model->ready = false;
    return;
  }

  const bool ble_connected = bth_usb_driver_is_connected();
  if (ble_connected) {
    model->transport = COMM_TRANSPORT_BLE;
    model->ready = true;
    return;
  }

  if (model->ble_retry_active) {
    const int64_t elapsed_us = esp_timer_get_time() - model->ble_retry_start_us;
    if (elapsed_us < BLE_RETRY_WINDOW_US) {
      communication_model_set_pairing(model, true);
      model->transport = COMM_TRANSPORT_BLE;
      model->ready = true;
      return;
    }

    model->ble_retry_active = false;
    communication_model_set_pairing(model, false);
  }

  model->transport = COMM_TRANSPORT_IDLE;
  model->ready = true;
}

bool communication_model_is_ready(const communication_model_t *model) {
  return model ? model->ready : false;
}

bool communication_model_is_connected(const communication_model_t *model) {
  if (!model) {
    return false;
  }

  if (model->transport == COMM_TRANSPORT_USB) {
    return model->usb_connected;
  }

  if (model->transport == COMM_TRANSPORT_BLE) {
    return bth_usb_driver_is_connected();
  }

  return false;
}

bool communication_model_is_pairing_enabled(
    const communication_model_t *model) {
  if (!model || !model->ble_ready) {
    return false;
  }

  return model->ble_pairing_enabled;
}

communication_transport_t
communication_model_get_transport(const communication_model_t *model) {
  return model ? model->transport : COMM_TRANSPORT_IDLE;
}

esp_err_t communication_model_toggle_pairing(communication_model_t *model) {
  if (!model || !model->ble_ready || model->usb_connected) {
    return ESP_ERR_INVALID_STATE;
  }

  if (model->ble_pairing_enabled) {
    model->ble_retry_active = false;
    communication_model_set_pairing(model, false);
    return ESP_OK;
  }

  communication_model_request_retry(model);
  return ESP_OK;
}

esp_err_t communication_model_send_scroll(communication_model_t *model,
                                          int8_t wheel) {
  if (!model) {
    return ESP_ERR_INVALID_ARG;
  }

  if (model->transport == COMM_TRANSPORT_USB) {
    return bth_usb_driver_send_scroll_usb(wheel);
  }

  if (model->transport == COMM_TRANSPORT_BLE) {
    if (!bth_usb_driver_is_connected()) {
      return ESP_ERR_INVALID_STATE;
    }
    return bth_usb_driver_send_scroll(wheel);
  }

  return ESP_ERR_INVALID_STATE;
}

esp_err_t communication_model_send_consumer(communication_model_t *model,
                                            uint16_t usage) {
  if (!model) {
    return ESP_ERR_INVALID_ARG;
  }

  if (model->transport == COMM_TRANSPORT_USB) {
    return bth_usb_driver_send_consumer_usb(usage);
  }

  if (model->transport == COMM_TRANSPORT_BLE) {
    if (!bth_usb_driver_is_connected()) {
      return ESP_ERR_INVALID_STATE;
    }
    return bth_usb_driver_send_consumer(usage);
  }

  return ESP_ERR_INVALID_STATE;
}

esp_err_t communication_model_send_key(communication_model_t *model,
                                       uint8_t keycode, uint8_t modifier) {
  if (!model) {
    return ESP_ERR_INVALID_ARG;
  }

  if (model->transport == COMM_TRANSPORT_USB) {
    return bth_usb_driver_send_key_usb(keycode, modifier);
  }

  if (model->transport == COMM_TRANSPORT_BLE) {
    if (!bth_usb_driver_is_connected()) {
      return ESP_ERR_INVALID_STATE;
    }
    return bth_usb_driver_send_key(keycode, modifier);
  }

  return ESP_ERR_INVALID_STATE;
}

esp_err_t communication_model_toggle_ble_connection(communication_model_t *model) {
  if (!model || !model->ble_ready) {
    return ESP_ERR_INVALID_STATE;
  }

  if (model->usb_connected) {
    return ESP_ERR_INVALID_STATE;
  }

  if (bth_usb_driver_is_connected() && !model->usb_connected) {
    esp_err_t err = bth_usb_driver_disconnect_ble();
    model->ble_retry_active = false;
    communication_model_set_pairing(model, false);
    communication_model_process(model);
    return err;
  }

  communication_model_request_retry(model);
  return ESP_OK;
}

const char *communication_model_connected_device_label(
    const communication_model_t *model) {
  if (!model) {
    return "SIN DISPOSITIVO";
  }

  if (model->transport == COMM_TRANSPORT_USB && model->usb_connected) {
    return "USB HID HOST";
  }

  if (bth_usb_driver_is_connected() && !model->usb_connected) {
    return "BT HID HOST";
  }

  return "SIN DISPOSITIVO";
}
