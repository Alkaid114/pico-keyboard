#include "bsp/board_api.h"
#include "keyboard_control.h"
#include "tusb.h"

extern "C" {

static void keyboard_report_task(void) {
  if (!tud_hid_ready())
    return;
  uint8_t payload[REPORT_PAYLOAD_KEYBOARD];
  if (keyboard_control_report(payload))
    (void)tud_hid_report(REPORT_ID_KEYBOARD, payload, sizeof payload);
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type, uint8_t *buffer,
                               uint16_t reqlen) {
  (void)instance;
  if (report_type == HID_REPORT_TYPE_FEATURE && report_id == REPORT_ID_STATUS)
    return keyboard_control_hid_status(buffer, reqlen);
  return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type, uint8_t const *buffer,
                           uint16_t bufsize) {
  (void)instance;
  if (report_type == HID_REPORT_TYPE_FEATURE && report_id == REPORT_ID_CONFIG)
    keyboard_control_hid_command(buffer, bufsize);
}
}

int main(void) {
  board_init();
  tusb_rhport_init_t const init = {.role = TUSB_ROLE_DEVICE,
                                   .speed = TUSB_SPEED_AUTO};
  tusb_init(0, &init);
  keyboard_control_init(board_millis());

  while (true) {
    tud_task();
    uint32_t const now_ms = board_millis();
    keyboard_control_task(now_ms);
    keyboard_report_task();
    tight_loop_contents();
  }
}
