# pico-keyboard

通过HID Feature报告控制的RP2040 USB HID键盘

## 当前USB身份

```text
VID:          046d
PID:          c339
Manufacturer: Logitech
Product:      PRO Gaming Keyboard
Polling:      1 ms
EP0:          8 bytes
```

## 编译

```sh
cmake -B build
cmake --build build
```

生成固件位于：

```text
build/pico_keyboard.uf2
```

### 主机端示例脚本

`keyboardctl.py` ：

- 作为命令行工具发送控制命令
- 作为 Python 模块，为其他脚本提供 `KeyboardClient` 通信包装层

linux默认使用 `hidraw`，Windows和macOS默认使用 `hidapi`。
