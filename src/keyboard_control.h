#pragma once

#include "device_config.h"

#include <stdbool.h>
#include <stdint.h>

enum {
  KEY_CMD_PING = 0x01,
  KEY_CMD_RELEASE = 0x09,
  KEY_CMD_BEGIN = 0x0B,
  KEY_CMD_PART = 0x0C,
  KEY_CMD_COMMIT = 0x0D,
};

#define KEY_STATUS_MAGIC 0xA0
#define KEY_PROTOCOL_VERSION 4

void keyboard_control_init(uint32_t now_ms);
void keyboard_control_task(uint32_t now_ms);
void keyboard_control_hid_command(uint8_t const *payload, uint16_t len);
uint16_t keyboard_control_hid_status(uint8_t *payload, uint16_t maxlen);
bool keyboard_control_report(uint8_t payload[REPORT_PAYLOAD_KEYBOARD]);
