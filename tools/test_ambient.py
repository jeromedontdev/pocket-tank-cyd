"""Test CYD light-sensor normalization, filtering and night hysteresis."""
import argparse
from pathlib import Path
import subprocess
import tempfile


HARNESS = r"""
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include "board_hardware.h"
#include <stdio.h>
#include <string.h>
#include "tank.h"
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
enum { SCENE_BALANCED, SCENE_SIMPLE, SCENE_ENHANCED, SCENE_DETAIL_COUNT };
enum { ROOM_LIGHT_OFF, ROOM_LIGHT_DIM, ROOM_LIGHT_NIGHT };
enum { BACK_LED_OFF, BACK_LED_GLOW, BACK_LED_ALERTS };
static int s_room, s_led, s_dark_raw, s_lit_raw, raw;
static float s_base, s_base_saved, s_base_save_t;
static float s_raw_avg, s_sample_t, s_dark_for, s_lit_for, s_phase;
static bool s_dark;
static uint8_t s_scene_detail, saved_simple, saved_rotation;
static bool s_rotation;
static bool fail_save;
static bool nvs_put(const char *key, uint8_t value) {
    assert(!strcmp(key, "simple") || !strcmp(key, "rotate"));
    if (fail_save) return false;
    if (!strcmp(key, "simple")) saved_simple = value;
    else saved_rotation = value;
    return true;
}
static int64_t s_override_until;
static float led_level;
static int led_r, led_g, led_b;
typedef int nvs_handle_t;
#define ESP_OK 0
#define NVS_READWRITE 1
static int nvs_open(const char *n, int mode, nvs_handle_t *h) {
    (void)n; (void)mode; *h = 1; return 0;
}
static int nvs_set_u16(nvs_handle_t h, const char *k, uint16_t v) {
    (void)h; (void)k; (void)v; return 0;
}
static int nvs_commit(nvs_handle_t h) { (void)h; return 0; }
static void nvs_close(nvs_handle_t h) { (void)h; }
static int ambient_ldr_raw(void) { return raw; }
static int64_t esp_timer_get_time(void) { return 0; }
static void ambient_led(int r, int g, int b) { led_r = r; led_g = g; led_b = b; }
static void led_from_rgb(uint32_t rgb, float level) { (void)rgb; led_level = level; }
static uint32_t saturate(uint32_t rgb) { return rgb; }
static uint32_t render_glow_rgb(const tank_t *t) { (void)t; return 0; }
"""

TEST = r"""
static void reset(void) {
    s_room = ROOM_LIGHT_NIGHT; s_led = BACK_LED_OFF;
    s_base = s_base_saved = 23; s_raw_avg = 250;
    s_sample_t = s_dark_for = s_lit_for = s_base_save_t = 0;
    s_dark_raw = s_lit_raw = 0; s_dark = false;
    raw = 250;
}
static void run(tank_t *t, float seconds, float dt) {
    for (int i = 0; i < (int)lroundf(seconds / dt); i++) ambient_tick(t, dt);
}
int main(void) {
    tank_t tank = {0};
    assert(!ambient_rotation());
    assert(ambient_set_rotation(true) && saved_rotation == 1 && ambient_rotation());
    fail_save = true;
    assert(!ambient_set_rotation(false) && saved_rotation == 1 && ambient_rotation());
    fail_save = false;
    assert(ambient_set_rotation(false) && saved_rotation == 0 && !ambient_rotation());
    assert(ambient_scene_detail() == SCENE_BALANCED);
    assert(ambient_set_scene_detail(SCENE_SIMPLE) && saved_simple == SCENE_SIMPLE && ambient_scene_detail() == SCENE_SIMPLE);
    fail_save = true;
    assert(!ambient_set_scene_detail(SCENE_ENHANCED) && saved_simple == SCENE_SIMPLE && ambient_scene_detail() == SCENE_SIMPLE);
    fail_save = false;
    assert(ambient_set_scene_detail(SCENE_ENHANCED) && saved_simple == SCENE_ENHANCED && ambient_scene_detail() == SCENE_ENHANCED);
    assert(!ambient_set_scene_detail(-1) && !ambient_set_scene_detail(SCENE_DETAIL_COUNT));
    assert(ambient_set_scene_detail(SCENE_BALANCED) && saved_simple == SCENE_BALANCED);
    reset();
    assert(ambient_room_pct() >= 85);
    assert(ambient_brightness_pct(100) >= 70);
    raw = 350;
    run(&tank, 2, 0.25f);
    assert(ambient_brightness_pct(100) >= 65 && !ambient_force_night());
    reset();
    raw = 1500;
    run(&tank, 1, 0.25f);
    assert(ambient_brightness_pct(100) >= 30 && ambient_brightness_pct(100) <= 40 && !ambient_force_night());
    raw = 250;
    run(&tank, 30, 0.25f);
    assert(ambient_brightness_pct(100) >= 70 && !ambient_force_night());
    raw = 1500;
    run(&tank, 25, 0.25f);
    assert(!ambient_force_night());
    run(&tank, 35, 0.25f);
    assert(ambient_force_night() && ambient_brightness_pct(100) == 2);
    raw = 250;
    run(&tank, 40, 0.25f);
    assert(!ambient_force_night());
    s_room = ROOM_LIGHT_OFF;
    assert(ambient_brightness_pct(60) == 60 && !ambient_force_night());
    s_room = ROOM_LIGHT_DIM; s_dark = true;
    assert(!ambient_force_night());
    s_dark_raw = 1500; s_lit_raw = 250; s_raw_avg = 875;
    assert(ambient_room_pct() == 50);
    reset(); raw = 1500; s_raw_avg = 1500;
    run(&tank, 29, 1);
    assert(!ambient_force_night());
    run(&tank, 1, 1);
    assert(ambient_force_night());
    s_room = ROOM_LIGHT_DIM;
    s_dark_raw = 1500; s_lit_raw = 250;
    int previous = 0;
    for (int room = 0; room <= 100; room++) {
        s_raw_avg = 1500 - room * 12.5f;
        int screen = ambient_brightness_pct(100);
        assert(screen >= previous && screen <= 100);
        previous = screen;
        for (int mode = BACK_LED_GLOW; mode <= BACK_LED_ALERTS; mode++)
            for (int signal = 0; signal < 3; signal++)
                for (int night = 0; night < 2; night++) {
                    tank.night = night; tank.ravenous = signal == 1;
                    tank.visitor_left = signal == 2 ? 10 : 0;
                    s_led = mode; s_phase = 0;
                    ambient_tick(&tank, 0);
                    float dimmed = led_level;
                    s_room = ROOM_LIGHT_OFF;
                    ambient_tick(&tank, 0);
                    float full = led_level;
                    s_room = ROOM_LIGHT_DIM;
                    assert(fabsf(dimmed - full * room_light_gain()) < .00001f);
                }
        if (room == 0) assert(screen == 2 && ambient_brightness_pct(10) == 1);
        if (room == 25) assert(screen == 8 && ambient_brightness_pct(60) == 5);
        if (room == 50) assert(screen == 27 && ambient_brightness_pct(60) == 16);
        if (room == 100) assert(screen == 100 && ambient_brightness_pct(60) == 60);
    }
    s_raw_avg = -1;
    assert(ambient_brightness_pct(60) == 60 && room_light_gain() == 1);
    s_led = BACK_LED_OFF;
    ambient_tick(&tank, 0);
    assert(!led_r && !led_g && !led_b);
    puts("PASS: shared quadratic screen/LED dimming, exact low-light thresholds, monotonic curve, glow/alerts/day/night, OFF/unavailable bypass, filtered shadows and night hysteresis");
}
"""

SENSOR_HARNESS = r"""
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#define ESP_OK 0
#define ESP_LOGE(...) ((void)0)
#define ROOM_LIGHT_OFF 0
#define ROOM_LIGHT_MODES 3
#define CYD_LDR_ADC_CHANNEL 6
static int writes, reads;
static uint8_t s_room;
static int s_adc;
static bool s_adc_ready = true;
static int adc_oneshot_read(int unit, int channel, int *raw) {
    (void)unit; (void)channel; reads++; *raw = 123; return ESP_OK;
}
static bool nvs_put(const char *key, uint8_t value) {
    (void)key; (void)value; writes++; return true;
}
"""

SENSOR_TEST = r"""
int main(void) {
    assert(ambient_set_room_mode(0) && s_room == 0 && writes == 1);
#if CYD_HAS_LDR
    assert(ambient_ldr_raw() == 123 && reads == 1);
    assert(ambient_set_room_mode(1) && s_room == 1 && writes == 2);
    assert(ambient_set_room_mode(2) && s_room == 2 && writes == 3);
#else
    assert(ambient_ldr_raw() == -1 && reads == 0);
    assert(!ambient_set_room_mode(1) && s_room == 0 && writes == 1);
    assert(!ambient_set_room_mode(2) && s_room == 0 && writes == 1);
#endif
    assert(!ambient_set_room_mode(-1) && !ambient_set_room_mode(3));
}
"""

ROTATION_HARNESS = r"""
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
typedef int nvs_handle_t;
typedef int esp_err_t;
#define ESP_OK 0
#define NVS_READONLY 0
#define NVS_READWRITE 1
#define ESP_LOGE(...) ((void)0)
static bool s_rotation, exists, fail_commit;
static uint8_t stored, pending;
static int nvs_open(const char *ns, int mode, nvs_handle_t *h) {
    assert(!strcmp(ns, "tank")); (void)mode; *h = 1; return ESP_OK;
}
static int nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *value) {
    (void)h; assert(!strcmp(key, "rotate"));
    if (!exists) return 1;
    *value = stored; return ESP_OK;
}
static int nvs_set_u8(nvs_handle_t h, const char *key, uint8_t value) {
    (void)h; assert(!strcmp(key, "rotate")); pending = value; return ESP_OK;
}
static int nvs_commit(nvs_handle_t h) {
    (void)h; if (fail_commit) return 1;
    stored = pending; exists = true; return ESP_OK;
}
static void nvs_close(nvs_handle_t h) { (void)h; }
"""

ROTATION_TEST = r"""
int main(void) {
    load_rotation(); assert(!ambient_rotation());
    assert(ambient_set_rotation(true));
    s_rotation = false; load_rotation(); assert(ambient_rotation());
    fail_commit = true;
    assert(!ambient_set_rotation(false) && ambient_rotation());
    s_rotation = false; load_rotation(); assert(ambient_rotation());
    fail_commit = false;
    assert(ambient_set_rotation(false));
    s_rotation = true; load_rotation(); assert(!ambient_rotation());
    stored = 2; s_rotation = true; load_rotation(); assert(!ambient_rotation());
}
"""

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="cc")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    firmware = root / "firmware" / "main"
    source = (firmware / "ambient.c").read_text()
    pins = (firmware / "board_pins.h").read_text()
    floor = next(line for line in pins.splitlines()
                 if line.startswith("#define CYD_LDR_MIN_BASE"))
    policy = source[source.index("#define LDR_DARK_RATIO"):
                    source.index("bool ambient_room_dark(")]
    scene = source[source.index("int ambient_scene_detail("):
                   source.index("bool ambient_set_room_mode(")]
    nvs = source[source.index("static uint8_t nvs_get("):
                 source.index("void ambient_init(")]
    load_rotation = next(line for line in source.splitlines()
                         if 's_rotation = nvs_get("rotate"' in line)
    rotation = source[source.index("bool ambient_rotation("):
                      source.index("bool ambient_set_scene_detail(")]
    filtering = source[source.index("static void learn_base("):
                       source.index("static void led_from_rgb(")]
    tick = source[source.index("void ambient_tick("):source.index("void ambient_log(")]
    with tempfile.TemporaryDirectory(prefix="cyd-ambient-test-") as folder:
        folder = Path(folder)
        test = folder / "test.c"
        test.write_text(HARNESS + floor + "\n" + scene + policy + filtering + tick + TEST)
        executable = folder / "test.exe"
        command = [args.cc]
        if Path(args.cc).stem.lower() == "zig":
            command.append("cc")
        subprocess.run(command + ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                  "-I" + str(root / "common"), str(test),
                                  "-o", str(executable), "-lm"], check=True)
        subprocess.run([str(executable)], check=True)
        test.write_text(ROTATION_HARNESS + nvs + "\nstatic void load_rotation(void) {\n" +
                        load_rotation + "\n}\n" + rotation + ROTATION_TEST)
        subprocess.run(command + ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                  str(test), "-o", str(executable)], check=True)
        subprocess.run([str(executable)], check=True)
        sensor = source[source.index("int ambient_ldr_raw("):
                        source.index("/* The CYD's sensor")]
        setter = source[source.index("bool ambient_set_room_mode("):
                        source.index("bool ambient_set_led_mode(")]
        for has_ldr in (0, 1):
            test.write_text(f"#define CYD_HAS_LDR {has_ldr}\n#define PT_BOARD_ELEGOO {1 - has_ldr}\n" +
                            '#include "board_hardware.h"\n' + SENSOR_HARNESS +
                            sensor + setter + SENSOR_TEST)
            subprocess.run(command + ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                      "-I" + str(root / "common"), str(test), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)
        print("PASS: CYD LDR works; ESP32-32E never reads battery ADC or persists unsupported DIM/NIGHT")


if __name__ == "__main__":
    main()
