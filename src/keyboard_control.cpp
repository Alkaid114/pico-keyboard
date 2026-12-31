#include "keyboard_control.h"

#include <array>
#include <cstdint>
#include <cstring>

namespace {

constexpr uint8_t CONTROL_OK = 0u;
constexpr uint8_t CONTROL_ERR = 1u;
constexpr uint16_t STATUS_LEN = 15u;
constexpr size_t QUEUE_CAPACITY = 16u;
constexpr size_t MAX_KEYS = 32u;
constexpr size_t MAX_ACTIVE_KEYS = 102u;

struct Key {
  uint8_t keycode;
  uint16_t duration_ms;
};

struct Command {
  uint8_t modifiers;
  uint8_t count;
  std::array<Key, MAX_KEYS> keys;
};

struct ActiveKey {
  uint8_t keycode;
  uint8_t modifiers;
  uint32_t expires_ms;
};

class KeyboardController {
public:
  void init(uint32_t now_ms);
  void task(uint32_t now_ms);
  void handle_command(uint8_t const *payload, uint16_t len);
  uint16_t status(uint8_t *payload, uint16_t maxlen) const;
  bool take_report(uint8_t payload[REPORT_PAYLOAD_KEYBOARD]);

private:
  bool commit_upload();
  bool receive_part(uint8_t const *payload, uint16_t len);
  void start_next(uint32_t now_ms);

  uint32_t now_ms_ = 0;
  uint32_t boot_ms_ = 0;
  uint8_t last_command_ = 0;
  uint8_t last_result_ = CONTROL_OK;
  std::array<Command, QUEUE_CAPACITY> queue_{};
  size_t queue_head_ = 0;
  size_t queue_count_ = 0;
  Command upload_{};
  uint32_t upload_received_ = 0;
  bool upload_valid_ = false;
  std::array<ActiveKey, MAX_ACTIVE_KEYS> active_{};
  size_t active_count_ = 0;
  bool report_dirty_ = false;
};

KeyboardController controller;

void KeyboardController::init(uint32_t now_ms) {
  now_ms_ = now_ms;
  boot_ms_ = now_ms;
  last_command_ = 0;
  last_result_ = CONTROL_OK;
  queue_head_ = 0;
  queue_count_ = 0;
  upload_valid_ = false;
  upload_received_ = 0;
  active_count_ = 0;
  report_dirty_ = false;
  queue_.fill({});
  active_.fill({});
}

bool KeyboardController::commit_upload() {
  if (!upload_valid_ || queue_count_ >= QUEUE_CAPACITY)
    return false;
  uint32_t const expected =
      upload_.count == 32u ? 0xFFFFFFFFu : ((1u << upload_.count) - 1u);
  if (upload_received_ != expected)
    return false;
  size_t const slot = (queue_head_ + queue_count_) % QUEUE_CAPACITY;
  queue_[slot] = upload_;
  ++queue_count_;
  upload_valid_ = false;
  upload_received_ = 0;
  return true;
}

void KeyboardController::start_next(uint32_t now_ms) {
  if (!queue_count_ || report_dirty_)
    return;
  Command const &command = queue_[queue_head_];
  queue_head_ = (queue_head_ + 1u) % QUEUE_CAPACITY;
  --queue_count_;
  for (size_t i = 0; i < command.count; ++i) {
    uint8_t const keycode = command.keys[i].keycode;
    uint32_t const expires_ms = now_ms + command.keys[i].duration_ms;
    bool found = false;
    for (size_t j = 0; j < active_count_; ++j) {
      if (active_[j].keycode != keycode)
        continue;
      if (static_cast<int32_t>(expires_ms - active_[j].expires_ms) > 0)
        active_[j].expires_ms = expires_ms;
      active_[j].modifiers |= command.modifiers;
      found = true;
      break;
    }
    if (!found && active_count_ < MAX_ACTIVE_KEYS) {
      active_[active_count_] = {keycode, command.modifiers, expires_ms};
      ++active_count_;
    }
  }
  report_dirty_ = true;
}

void KeyboardController::task(uint32_t now_ms) {
  now_ms_ = now_ms;
  start_next(now_ms);
  if (!active_count_)
    return;

  size_t count = 0;
  for (size_t i = 0; i < active_count_; ++i) {
    if (static_cast<int32_t>(active_[i].expires_ms - now_ms) > 0) {
      if (count != i)
        active_[count] = active_[i];
      ++count;
    }
  }
  if (count == active_count_)
    return;

  active_count_ = count;
  report_dirty_ = true;
}

bool KeyboardController::receive_part(uint8_t const *payload, uint16_t len) {
  uint8_t const offset = payload[1];
  uint8_t const count = payload[2];
  if (!upload_valid_ || !count || offset >= upload_.count ||
      count > upload_.count - offset || len < 3u + (uint16_t)count * 3u)
    return false;
  for (uint8_t i = 0; i < count; ++i) {
    uint8_t const index = offset + i;
    uint8_t const *const entry = payload + 3u + i * 3u;
    uint16_t const duration = (uint16_t)entry[1] | ((uint16_t)entry[2] << 8);
    if (entry[0] > 0x65 || !duration) {
      upload_valid_ = false;
      return false;
    }
    upload_.keys[index].keycode = entry[0];
    upload_.keys[index].duration_ms = duration;
    upload_received_ |= (1u << index);
  }
  return true;
}

void KeyboardController::handle_command(uint8_t const *payload, uint16_t len) {
  if (!len)
    return;
  last_command_ = payload[0];
  switch (payload[0]) {
  case KEY_CMD_PING:
    last_result_ = CONTROL_OK;
    break;
  case KEY_CMD_BEGIN:
    upload_valid_ = len >= 3 && payload[2] > 0 && payload[2] <= MAX_KEYS;
    upload_received_ = 0;
    if (upload_valid_) {
      upload_ = {};
      upload_.modifiers = payload[1];
      upload_.count = payload[2];
    }
    last_result_ = upload_valid_ ? CONTROL_OK : CONTROL_ERR;
    break;
  case KEY_CMD_PART:
    last_result_ =
        len >= 3 && receive_part(payload, len) ? CONTROL_OK : CONTROL_ERR;
    break;
  case KEY_CMD_COMMIT:
    last_result_ = commit_upload() ? CONTROL_OK : CONTROL_ERR;
    break;
  case KEY_CMD_RELEASE:
    queue_count_ = 0;
    upload_valid_ = false;
    upload_received_ = 0;
    active_count_ = 0;
    active_.fill({});
    report_dirty_ = true;
    last_result_ = CONTROL_OK;
    break;
  default:
    last_result_ = CONTROL_ERR;
    break;
  }
}

bool KeyboardController::take_report(uint8_t payload[REPORT_PAYLOAD_KEYBOARD]) {
  if (!report_dirty_)
    return false;
  std::memset(payload, 0, REPORT_PAYLOAD_KEYBOARD);
  uint8_t modifiers = 0;
  for (size_t i = 0; i < active_count_; ++i) {
    uint8_t const keycode = active_[i].keycode;
    modifiers |= active_[i].modifiers;
    payload[2u + (keycode >> 3)] |= static_cast<uint8_t>(1u << (keycode & 7u));
  }
  payload[0] = modifiers;
  report_dirty_ = false;
  return true;
}

uint16_t KeyboardController::status(uint8_t *payload, uint16_t maxlen) const {
  if (maxlen < STATUS_LEN)
    return 0;
  std::memset(payload, 0, STATUS_LEN);
  payload[0] = KEY_STATUS_MAGIC;
  payload[1] = KEY_PROTOCOL_VERSION;
  payload[2] = queue_count_;
  payload[3] = active_count_;
  payload[4] = upload_valid_ ? 1u : 0u;
  payload[5] = last_command_;
  payload[6] = last_result_;
  uint32_t const uptime_s = (now_ms_ - boot_ms_) / 1000u;
  std::memcpy(payload + 7, &uptime_s, sizeof uptime_s);
  payload[11] = QUEUE_CAPACITY;
  payload[12] = MAX_KEYS;
  return STATUS_LEN;
}

} // namespace

void keyboard_control_init(uint32_t now_ms) { controller.init(now_ms); }
void keyboard_control_task(uint32_t now_ms) { controller.task(now_ms); }
void keyboard_control_hid_command(uint8_t const *payload, uint16_t len) {
  controller.handle_command(payload, len);
}
uint16_t keyboard_control_hid_status(uint8_t *payload, uint16_t maxlen) {
  return controller.status(payload, maxlen);
}
bool keyboard_control_report(uint8_t payload[REPORT_PAYLOAD_KEYBOARD]) {
  return controller.take_report(payload);
}
