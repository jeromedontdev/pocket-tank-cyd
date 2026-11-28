"""Explicit release identities for the two supported display boards."""
from dataclasses import dataclass


@dataclass(frozen=True)
class Board:
    identity: str
    name: str
    image_prefix: str
    asset_prefix: str

    @property
    def marker(self):
        return b"PTBOARD\0" + self.identity.encode("ascii").ljust(24, b"\0")


BOARDS = {
    "cyd": Board("cyd2432s028", "ESP32-2432S028 CYD", "pocket-tank-cyd", ""),
    "elegoo": Board("elegoo28", "ESP32-32E 2.8-inch ILI9341V",
                    "pocket-tank-elegoo", "elegoo-"),
    "unified": Board("cydesp32profiles", "CYD / ESP32-32E saved hardware profiles",
                     "pocket-tank-unified", "unified-"),
}

HARDWARE_PROFILES = {
    "cyd": BOARDS["cyd"],
    "elegoo": BOARDS["elegoo"],
    "cyd-st7789-bgr": Board("cydst7789bgr", "CYD ST7789 BGR (experimental)",
                            "pocket-tank-unified", "cyd-st7789-bgr-"),
    "cyd-ili9341": Board("cydili9341", "CYD ILI9341 (experimental)",
                         "pocket-tank-unified", "cyd-ili9341-"),
    "cyd-ili9341-v2": Board("cydili9341v2", "CYD ILI9341 inverted (experimental)",
                            "pocket-tank-unified", "cyd-ili9341-v2-"),
    "cyd-st7789-m3": Board("cydst7789m3", "CYD ST7789 SPI mode 3 (experimental)",
                           "pocket-tank-unified", "cyd-st7789-m3-"),
}
