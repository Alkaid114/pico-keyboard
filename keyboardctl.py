#!/usr/bin/env python3

import argparse
import os
import sys
import struct
from typing import Protocol


class FeatureTransport(Protocol):
    def send(self, payload: bytes) -> None: ...

    def status(self) -> bytes: ...

    def close(self) -> None: ...


class KeyboardClient:
    def __init__(
        self,
        backend: str = "auto",
        device: str | None = None,
        vid: int | None = None,
        pid: int | None = None,
    ) -> None:
        self._transport = open_transport(
            backend,
            device,
            DEFAULT_VID if vid is None else vid,
            DEFAULT_PID if pid is None else pid,
        )

    def send_payload(self, payload: bytes) -> None:
        self._transport.send(payload)

    def send_key_command(self, modifier: int, keys: list[tuple[str, int]]) -> None:
        values = [str(modifier)]
        for symbol, duration in keys:
            values.extend((symbol, str(duration)))
        for payload in key_payloads(values):
            self._transport.send(payload)

    def ping(self) -> None:
        self._transport.send(bytes([CMD_PING]))

    def release(self) -> None:
        self._transport.send(bytes([CMD_RELEASE]))

    def status(self) -> bytes:
        return self._transport.status()

    def close(self) -> None:
        self._transport.close()

    def __enter__(self) -> "KeyboardClient":
        return self

    def __exit__(self, exc_type: object, exc: object, traceback: object) -> None:
        self.close()

DEFAULT_VID = 0x046D
DEFAULT_PID = 0xC339
REPORT_ID_CONFIG = 0x0F
REPORT_ID_STATUS = 0x10
REPORT_LEN = 16

CMD_PING = 0x01
CMD_RELEASE = 0x09
CMD_BEGIN = 0x0B
CMD_PART = 0x0C
CMD_COMMIT = 0x0D
LEFT_SHIFT = 0x02

KEY_NAMES = {
    "ENTER": 0x28,
    "ESC": 0x29,
    "ESCAPE": 0x29,
    "BACKSPACE": 0x2A,
    "TAB": 0x2B,
    "SPACE": 0x2C,
    "MINUS": 0x2D,
    "EQUAL": 0x2E,
    "LEFT_BRACKET": 0x2F,
    "RIGHT_BRACKET": 0x30,
    "BACKSLASH": 0x31,
    "SEMICOLON": 0x33,
    "APOSTROPHE": 0x34,
    "GRAVE": 0x35,
    "COMMA": 0x36,
    "PERIOD": 0x37,
    "SLASH": 0x38,
    "CAPS_LOCK": 0x39,
    "PRINT_SCREEN": 0x46,
    "SCROLL_LOCK": 0x47,
    "PAUSE": 0x48,
    "INSERT": 0x49,
    "HOME": 0x4A,
    "PAGE_UP": 0x4B,
    "DELETE": 0x4C,
    "END": 0x4D,
    "PAGE_DOWN": 0x4E,
    "RIGHT": 0x4F,
    "LEFT": 0x50,
    "DOWN": 0x51,
    "UP": 0x52,
}
KEY_NAMES.update({f"F{i}": 0x3A + i - 1 for i in range(1, 13)})

SHIFTED_SYMBOLS = {
    "!": (0x1E, LEFT_SHIFT),
    "@": (0x1F, LEFT_SHIFT),
    "#": (0x20, LEFT_SHIFT),
    "$": (0x21, LEFT_SHIFT),
    "%": (0x22, LEFT_SHIFT),
    "^": (0x23, LEFT_SHIFT),
    "&": (0x24, LEFT_SHIFT),
    "*": (0x25, LEFT_SHIFT),
    "(": (0x26, LEFT_SHIFT),
    ")": (0x27, LEFT_SHIFT),
    "_": (0x2D, LEFT_SHIFT),
    "+": (0x2E, LEFT_SHIFT),
    "{": (0x2F, LEFT_SHIFT),
    "}": (0x30, LEFT_SHIFT),
    "|": (0x31, LEFT_SHIFT),
    ":": (0x33, LEFT_SHIFT),
    '"': (0x34, LEFT_SHIFT),
    "~": (0x35, LEFT_SHIFT),
    "<": (0x36, LEFT_SHIFT),
    ">": (0x37, LEFT_SHIFT),
    "?": (0x38, LEFT_SHIFT),
}

PLAIN_SYMBOLS = {
    "-": 0x2D,
    "=": 0x2E,
    "[": 0x2F,
    "]": 0x30,
    "\\": 0x31,
    ";": 0x33,
    "'": 0x34,
    "`": 0x35,
    ",": 0x36,
    ".": 0x37,
    "/": 0x38,
    " ": 0x2C,
}


def _ioc(direction: int, kind: str, number: int, size: int) -> int:
    return (direction << 30) | (size << 16) | (ord(kind) << 8) | number


def hid_set_feature(size: int) -> int:
    return _ioc(3, "H", 0x06, size)


def hid_get_feature(size: int) -> int:
    return _ioc(3, "H", 0x07, size)


def find_hidraw(vid: int, pid: int) -> str | None:
    import fcntl
    import glob

    for node in sorted(glob.glob("/sys/class/hidraw/hidraw*")):
        try:
            text = open(os.path.join(node, "device", "uevent"), encoding="utf-8").read()
        except OSError:
            continue
        for line in text.splitlines():
            if line.startswith("HID_ID="):
                parts = line.split("=", 1)[1].split(":")
                if len(parts) == 3 and int(parts[1], 16) == vid and int(parts[2], 16) == pid:
                    return "/dev/" + os.path.basename(node)
    return None


class HidrawTransport:
    def __init__(self, path: str) -> None:
        import fcntl

        self._fcntl = fcntl
        self._fd = os.open(path, os.O_RDWR)

    def send(self, payload: bytes) -> None:
        report = bytearray(REPORT_LEN)
        report[0] = REPORT_ID_CONFIG
        report[1 : 1 + len(payload)] = payload
        self._fcntl.ioctl(self._fd, hid_set_feature(REPORT_LEN), report)

    def status(self) -> bytes:
        report = bytearray(REPORT_LEN)
        report[0] = REPORT_ID_STATUS
        self._fcntl.ioctl(self._fd, hid_get_feature(REPORT_LEN), report)
        return bytes(report)

    def close(self) -> None:
        os.close(self._fd)


class HidApiTransport:
    def __init__(self, path: str | None, vid: int, pid: int) -> None:
        try:
            import hid
        except ImportError as exc:
            raise SystemExit(
                "the hidapi backend needs the 'hidapi' package; "
            ) from exc

        self._device = hid.device()
        if path:
            self._device.open_path(path.encode() if isinstance(path, str) else path)
            return

        devices = hid.enumerate(vid, pid)
        if not devices:
            raise SystemExit(f"no HID device with VID/PID {vid:04x}:{pid:04x}")

        # 这个协议只在厂商自定义集合（usage_page 0xFF00-0xFFFF）上，
        # 键盘/鼠标那些接口会拒绝 Feature Report，所以优先选它。
        devices.sort(key=lambda d: (
            not (0xFF00 <= d.get("usage_page", 0) <= 0xFFFF),
            d.get("interface_number", 0),
        ))
        self._device.open_path(devices[0]["path"])

    def send(self, payload: bytes) -> None:
        report = bytes([REPORT_ID_CONFIG]) + payload
        report += bytes(REPORT_LEN - len(report))
        result = self._device.send_feature_report(report)
        if result < 0:
            raise SystemExit("hidapi failed to send the Feature report")

    def status(self) -> bytes:
        report = bytes(self._device.get_feature_report(REPORT_ID_STATUS, REPORT_LEN))
        if len(report) != REPORT_LEN:
            raise SystemExit("hidapi returned a short status report")
        return report

    def close(self) -> None:
        self._device.close()


def open_transport(backend: str, path: str | None, vid: int, pid: int) -> FeatureTransport:
    if backend == "auto":
        backend = "hidapi" if sys.platform in {"win32", "darwin"} else "hidraw"
    if backend == "hidapi":
        return HidApiTransport(path, vid, pid)
    if not path:
        path = find_hidraw(vid, pid)
    if not path:
        raise SystemExit("no matching hidraw device found")
    return HidrawTransport(path)


def resolve_key(token: str) -> tuple[int, int]:
    """Resolve a US-layout symbol to (HID usage, required modifiers)."""
    if len(token) == 1:
        if "a" <= token <= "z":
            return 0x04 + ord(token) - ord("a"), 0
        if "A" <= token <= "Z":
            return 0x04 + ord(token) - ord("A"), LEFT_SHIFT
        if "1" <= token <= "9":
            return 0x1E + ord(token) - ord("1"), 0
        if token == "0":
            return 0x27, 0
        if token in SHIFTED_SYMBOLS:
            return SHIFTED_SYMBOLS[token]
        if token in PLAIN_SYMBOLS:
            return PLAIN_SYMBOLS[token], 0

    if token.lower().startswith(("0x", "0o", "0b")):
        try:
            value = int(token, 0)
        except ValueError:
            value = -1
        if 0 <= value <= 0x65:
            return value, 0

    named = KEY_NAMES.get(token.upper().replace("-", "_"))
    if named is not None:
        return named, 0
    raise SystemExit(f"unknown US keyboard symbol or HID keycode: {token!r}")


def key_payloads(values: list[str]) -> list[bytes]:
    if len(values) < 3 or len(values) % 2 == 0:
        raise SystemExit("key needs: MODIFIER SYMBOL DURATION_MS [SYMBOL DURATION_MS ...]")
    try:
        modifier = int(values[0], 0)
    except ValueError as exc:
        raise SystemExit("modifier must be an integer or hexadecimal mask") from exc
    if not 0 <= modifier <= 0xFF:
        raise SystemExit("modifier must be 0..255")
    count = (len(values) - 1) // 2
    if count > 6:
        raise SystemExit("one command supports at most six simultaneous keys")
    entries = []
    for symbol, duration_text in zip(values[1::2], values[2::2], strict=True):
        try:
            duration = int(duration_text, 0)
        except ValueError as exc:
            raise SystemExit("duration must be an integer in milliseconds") from exc
        keycode, required_modifier = resolve_key(symbol)
        if not 1 <= duration <= 0xFFFF:
            raise SystemExit("duration must be 1..65535 ms")
        entries.append(struct.pack("<BH", keycode, duration))
        modifier |= required_modifier
    payloads = [bytes([CMD_BEGIN, modifier, count])]
    for offset in range(0, count, 4):
        chunk = entries[offset : offset + 4]
        payloads.append(bytes([CMD_PART, offset, len(chunk)]) + b"".join(chunk))
    payloads.append(bytes([CMD_COMMIT]))
    return payloads


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--device")
    parser.add_argument("--vid", default=f"0x{DEFAULT_VID:04X}")
    parser.add_argument("--pid", default=f"0x{DEFAULT_PID:04X}")
    parser.add_argument(
        "--backend",
        choices=["auto", "hidraw", "hidapi"],
        default="auto",
        help="transport backend; auto uses hidapi on Windows and hidraw on Linux",
    )
    parser.add_argument("command", choices=["ping", "key", "release", "status"])
    parser.add_argument("values", nargs="*")
    args = parser.parse_args()
    vid = int(args.vid, 0)
    pid = int(args.pid, 0)
    with KeyboardClient(args.backend, args.device, vid, pid) as client:
        values = args.values
        if args.command == "key":
            for payload in key_payloads(values):
                client.send_payload(payload)
            print("OK KEY")
        elif args.command == "status":
            print(" ".join(f"{byte:02x}" for byte in client.status()))
        else:
            client.send_payload(bytes([CMD_PING if args.command == "ping" else CMD_RELEASE]))
            print("OK " + args.command.upper())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
