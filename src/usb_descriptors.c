#include "usb_descriptors.h"
#include "class/hid/hid.h"
#include "common/tusb_types.h"
#include "device/usbd.h"
#include "device_config.h"
#include "pico/unique_id.h"
#include <string.h>

tusb_desc_device_t const desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0,
    .bDeviceSubClass = 0,
    .bDeviceProtocol = 0,
    .bMaxPacketSize0 = KEYBOARD_EP0_SIZE,
    .idVendor = KEYBOARD_VID,
    .idProduct = KEYBOARD_PID,
    .bcdDevice = KEYBOARD_BCD_DEVICE,
    .iManufacturer = 1,
    .iProduct = 2,
    .iSerialNumber = 3,
    .bNumConfigurations = 1,
};

uint8_t const *tud_descriptor_device_cb(void) {
  return (uint8_t const *)&desc_device;
}

uint8_t const desc_hid_report[] = {
    0x05, 0x01,
    0x09, 0x06,
    0xA1, 0x01,               //
    0x85, REPORT_ID_KEYBOARD, //
    0x05, 0x07,
    0x19, 0xE0,
    0x29, 0xE7, //
    0x15, 0x00,
    0x25, 0x01,
    0x75, 0x01,
    0x95, 0x08,
    0x81, 0x02, //
    0x95, 0x01,
    0x75, 0x08,
    0x81, 0x01, // reserved
    0x05, 0x07,
    0x19, 0x00,
    0x29, 0x65,
    0x15, 0x00,
    0x25, 0x01,
    0x75, 0x01,
    0x95, 0x66, // 102 bits, usages 0x00..0x65
    0x81, 0x02, //
    0x95, 0x02,
    0x75, 0x01,
    0x81, 0x03, // 2-bit padding to byte-align the report
    0xC0,       //
    0x06, 0x00,
    0xFF, 0x09,
    0x01, 0xA1,
    0x01, //
    0x85, REPORT_ID_CONFIG,
    0x09, 0x02,
    0x15, 0x00,
    0x26, 0xFF,
    0x00, //
    0x75, 0x08,
    0x95, REPORT_PAYLOAD_VENDOR,
    0xB1, 0x02, //
    0x85, REPORT_ID_STATUS,
    0x09, 0x03,
    0x15, 0x00,
    0x26, 0xFF,
    0x00, //
    0x75, 0x08,
    0x95, REPORT_PAYLOAD_VENDOR,
    0xB1, 0x02,
    0xC0, //
};

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
  (void)instance;
  return desc_hid_report;
}

enum { ITF_NUM_HID = 0, ITF_NUM_TOTAL };
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)

uint8_t const desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN,
                          TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP,
                          KEYBOARD_MAX_POWER),
    TUD_HID_DESCRIPTOR(ITF_NUM_HID, 0, HID_ITF_PROTOCOL_NONE,
                       sizeof(desc_hid_report), 0x81, CFG_TUD_HID_EP_BUFSIZE,
                       KEYBOARD_EP_INTERVAL),
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  return desc_configuration;
}

static uint16_t desc_str[33];
char const *string_desc_arr[] = {
    (const char[]){0x09, 0x04},
    KEYBOARD_MANUFACTURER,
    KEYBOARD_PRODUCT,
    NULL,
};
static uint16_t build_serial(uint16_t *out) {
  pico_unique_board_id_t id;
  pico_get_unique_board_id(&id);
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < PICO_UNIQUE_BOARD_ID_SIZE_BYTES; ++i) {
    hash ^= id.id[i];
    hash *= 16777619u;
  }
  static char const hex[] = "0123456789ABCDEF";
  for (size_t i = 0; i < 12; ++i)
    out[i] = hex[(hash >> ((i % 4) * 4)) & 0x0F];
  return 12;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void)langid;
  size_t count = 0;
  if (index == 0) {
    desc_str[1] = 0x0409;
    count = 1;
  } else if (index == 1 || index == 2) {
    char const *text = string_desc_arr[index];
    count = strlen(text);
    if (count > 32)
      count = 32;
    for (size_t i = 0; i < count; ++i)
      desc_str[i + 1] = text[i];
  } else if (index == 3) {
    count = build_serial(desc_str + 1);
  } else {
    return NULL;
  }
  desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2u * count + 2u));
  return desc_str;
}
