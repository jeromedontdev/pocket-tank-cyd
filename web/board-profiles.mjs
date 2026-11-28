export const BOARDS = Object.freeze({
  cyd2432s028: Object.freeze({
    name: "CYD", manifest: "./manifest.json",
    update: "./update.json", app: "pocket-tank-cyd-app.bin",
  }),
  elegoo28: Object.freeze({
    name: "ESP32-32E", manifest: "./elegoo-manifest.json",
    update: "./elegoo-update.json", app: "pocket-tank-elegoo-app.bin",
  }),
  cydst7789bgr: Object.freeze({
    name: "CYD ST7789 BGR (experimental)", manifest: "./cyd-st7789-bgr-manifest.json",
    update: "./cyd-st7789-bgr-update.json", app: "pocket-tank-unified-app.bin",
  }),
  cydili9341: Object.freeze({
    name: "CYD ILI9341 (experimental)", manifest: "./cyd-ili9341-manifest.json",
    update: "./cyd-ili9341-update.json", app: "pocket-tank-unified-app.bin",
  }),
  cydili9341v2: Object.freeze({
    name: "CYD ILI9341 inverted (experimental)", manifest: "./cyd-ili9341-v2-manifest.json",
    update: "./cyd-ili9341-v2-update.json", app: "pocket-tank-unified-app.bin",
  }),
  cydst7789m3: Object.freeze({
    name: "CYD ST7789 SPI mode 3 (experimental)", manifest: "./cyd-st7789-m3-manifest.json",
    update: "./cyd-st7789-m3-update.json", app: "pocket-tank-unified-app.bin",
  }),
  cydesp32profiles: Object.freeze({
    name: "CYD / ESP32-32E saved hardware profiles", manifest: "./unified-manifest.json",
    update: "./unified-update.json", app: "pocket-tank-unified-app.bin",
  }),
});

export function boardProfile(identity) {
  if (!Object.hasOwn(BOARDS, identity)) throw new Error("Unsupported display board.");
  return BOARDS[identity];
}

export function boardMarker(identity) {
  boardProfile(identity);
  return new TextEncoder().encode("PTBOARD\0" + identity.padEnd(24, "\0"));
}
