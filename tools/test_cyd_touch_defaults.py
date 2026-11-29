"""Test actual touch defaults and calibrated coordinate transforms for both boards."""
import argparse
from pathlib import Path
import subprocess
import tempfile

HARNESS = r"""
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include "board_hardware.h"
#if PT_RUNTIME_HARDWARE
const board_hardware_t *board_hardware_current(void) {
    return board_hardware_lookup(PT_BOARD_ELEGOO ? BOARD_HARDWARE_ELEGOO : BOARD_HARDWARE_CYD);
}
#endif
static int TANK_W = 240, TANK_H = 180, s_bias_y;
static bool s_inverted;
"""

TEST = r"""
int main(void) {
    cyd_cal_default();
    float x, y;
    cal_point(40, 20, &x, &y);
    assert(x == (PT_BOARD_ELEGOO ? 199 : 40));
    assert(y == 20);
    cal_point(239, 179, &x, &y);
    assert(x == (PT_BOARD_ELEGOO ? 0 : 239) && y == 179);
    cal_point(0, 0, &x, &y);
    assert(x == (PT_BOARD_ELEGOO ? 239 : 0) && y == 0);
    for (int size = 0; size < 2; size++) {
        TANK_W = size ? 320 : 240; TANK_H = size ? 240 : 180;
        cal_view(40, 20, &x, &y);
        float upright_x = x, upright_y = y;
        s_inverted = true;
        cal_view(40, 20, &x, &y);
        assert(fabsf(x - (TANK_W - 1 - upright_x)) < 0.001f);
        assert(fabsf(y - (TANK_H - 1 - upright_y)) < 0.001f);
        s_inverted = false;
    }
    /* Previously working ESP32-32E calibration has negative X and positive Y.
       A fresh default must agree in direction, not flip the opposite axis. */
    if (PT_BOARD_ELEGOO) {
        const cyd_cal_t measured = {
            {-1.0133768320f, 0.0146672642f, 246.5437775f},
            {0.0024547693f, 1.0117053986f, -0.0095686167f},
        };
        for (int size = 0; size < 2; size++) {
            TANK_W = size ? 320 : 240; TANK_H = size ? 240 : 180;
            for (int side = 0; side < 2; side++)
                for (int bottom = 0; bottom < 2; bottom++) {
                    float rx = side ? 209 : 30, ry = bottom ? 149 : 30;
                    s_calibration = measured;
                    float measured_x, measured_y;
                    cal_point(rx, ry, &measured_x, &measured_y);
                    cyd_cal_default();
                    cal_point(rx, ry, &x, &y);
                    assert(fabsf(x - measured_x) < 12 * (TANK_W - 1) / 239);
                    assert(fabsf(y - measured_y) < 3 * (TANK_H - 1) / 179);
                }
        }
    }
    TANK_W = 240; TANK_H = 180;
    /* A saved calibration replaces defaults, without changing its input basis. */
    s_calibration = (cyd_cal_t){{0.95f, 0.02f, 3}, {0.01f, -0.96f, 176}};
    cal_point(40, 20, &x, &y);
    assert(fabsf(x - 41.4f) < 0.001f && fabsf(y - 157.2f) < 0.001f);
    TANK_W = 320; TANK_H = 240;
    cal_point(40, 20, &x, &y);
    assert(fabsf(x - 41.4f * 319 / 239) < 0.001f);
    assert(fabsf(y - 157.2f * 239 / 179) < 0.001f);
    puts("PASS: board-specific touch defaults and existing affine calibration at both UI sizes");
}
"""

BOOT_FRAME_HARNESS = r"""
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "memory_plan.h"
int TANK_W, TANK_H;
static int top, height;
static int s_cal_target;
static const float s_cal_targets[5][2] = {{30,30},{209,30},{30,149},{209,149},{120,90}};
static uint16_t *screen, *buffer;
static int render_tile_top(void) { return top; }
static int render_tile_bottom(void) { return height ? top + height : TANK_H; }
static void render_tile(int y, int h) { top = y; height = h; }
static void render_region(int left, int width) { assert(!left && !width); }
static void render_text(uint16_t *fb, int stride, int x, int y, int size, int color, const char *text) {
    (void)fb; (void)stride; (void)x; (void)y; (void)size; (void)color; (void)text;
}
static void display_port_flush(uint16_t *fb) {
    assert(fb == buffer && height > 0 && height <= PLAN_PIPELINE_ROWS);
    assert(TANK_W * height * (int)sizeof *fb <= PLAN_FB_BYTES);
    memcpy(screen + top * TANK_W, fb, (size_t)TANK_W * height * sizeof *fb);
}
"""

BOOT_FRAME_TEST = r"""
int main(void) {
    const size_t guard = 320 * 240 * sizeof(uint16_t);
    unsigned char *storage = malloc(PLAN_FB_BYTES + guard);
    assert(storage);
    buffer = (uint16_t *)storage;
    for (int scale = 0; scale < 2; scale++) {
        TANK_W = scale ? 320 : 240;
        TANK_H = scale ? 240 : 180;
        screen = calloc((size_t)TANK_W * TANK_H, sizeof *screen);
        assert(screen);
        for (s_cal_target = 0; s_cal_target < 5; s_cal_target++) {
            memset(storage, 0xa5, PLAN_FB_BYTES + guard);
            render_boot_calibration_frame(buffer);
            assert(top == 0 && height == 0);
            for (size_t i = PLAN_FB_BYTES; i < PLAN_FB_BYTES + guard; i++)
                assert(storage[i] == 0xa5);
            int x = (int)(s_cal_targets[s_cal_target][0] * TANK_W / 240);
            int y = (int)(s_cal_targets[s_cal_target][1] * TANK_H / 180);
            for (int d = -8; d <= 8; d++) {
                assert(screen[y * TANK_W + x + d] == 0xffff);
                assert(screen[(y + d) * TANK_W + x] == 0xffff);
            }
        }
        free(screen);
    }
    free(storage);
    puts("PASS: first-boot calibration fits the real framebuffer and draws every target at both scales");
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="cc")
    args = parser.parse_args()
    source = (Path(__file__).resolve().parent.parent / "firmware" / "main" / "touch_port_xpt2046.c").read_text()
    defaults = source[source.index("typedef struct { float x[3], y[3]; } cyd_cal_t;"):
                      source.index("static int s_cal_target")]
    start = source.index("static void cal_point(float rx, float ry, float *tx, float *ty) {")
    transform = source[start:source.index("\n}", start) + 2]
    start = source.index("static void cal_view(float rx, float ry, float *tx, float *ty) {")
    view = source[start:source.index("\n}", start) + 2]
    with tempfile.TemporaryDirectory(prefix="cyd-touch-defaults-") as folder:
        folder = Path(folder)
        test = folder / "test.c"
        test.write_text(HARNESS + defaults + transform + view + TEST)
        command = [args.cc]
        if Path(args.cc).stem.lower() == "zig":
            command.append("cc")
        for runtime in (0, 1):
            for elegoo in (0, 1):
                executable = folder / f"test-{runtime}-{elegoo}.exe"
                subprocess.run(command + ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                          f"-DPT_BOARD_ELEGOO={elegoo}",
                                          f"-DPT_BOARD_UNIFIED={runtime}",
                                          f"-DPT_RUNTIME_HARDWARE={runtime}",
                                          "-I" + str(Path(__file__).resolve().parent.parent / "common"), str(test), "-o",
                                          str(executable)], check=True)
                subprocess.run([str(executable)], check=True)
        main_source = (Path(__file__).resolve().parent.parent / "firmware" / "main" / "main.c").read_text()
        start = source.index("void touch_port_render_calibration(")
        calibration = source[start:source.index("\n}", start) + 2]
        start = main_source.index("static void render_boot_calibration_frame(")
        frame = main_source[start:main_source.index("\n}", start) + 2]
        test.write_text(BOOT_FRAME_HARNESS + calibration + frame + BOOT_FRAME_TEST)
        executable = folder / "boot-calibration.exe"
        subprocess.run(command + ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                  "-I", str(Path(__file__).resolve().parent.parent / "firmware" / "main"),
                                  "-I", str(Path(__file__).resolve().parent.parent / "common"),
                                  str(test), "-o", str(executable)], check=True)
        subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    main()
