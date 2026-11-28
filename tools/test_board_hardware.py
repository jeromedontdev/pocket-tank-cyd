"""Compile actual boot profile loading/provisioning with controlled NVS failures."""
import argparse
from pathlib import Path
import subprocess
import tempfile

MOCK = r"""
#ifndef MOCK_HARDWARE_H
#define MOCK_HARDWARE_H
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#define ESP_OK 0
#define ESP_ERR_NVS_NOT_FOUND 1
#define NVS_READONLY 0
#define NVS_READWRITE 1
#define ESP_LOGE(tag, ...) ((void)(tag), errors++)
#define ESP_LOGW(tag, ...) ((void)(tag))
#define ESP_LOGI(tag, ...) ((void)(tag))
#define pdMS_TO_TICKS(ms) (ms)
typedef int esp_err_t;
typedef int nvs_handle_t;
static int errors, saved_id, writes, commits, read_error, save_error, set_error, commit_error;
static int nvs_open(const char *ns, int mode, nvs_handle_t *handle) {
    assert(!strcmp(ns, "pt_hardware"));
    if (mode == NVS_READWRITE && save_error) return save_error;
    *handle = 1;
    return ESP_OK;
}
static int nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *value) {
    assert(h == 1 && !strcmp(key, "profile"));
    if (read_error) return read_error;
    *value = (uint8_t)saved_id;
    return ESP_OK;
}
static void nvs_close(nvs_handle_t h) { assert(h == 1); }
static int nvs_set_u8(nvs_handle_t h, const char *key, uint8_t value) {
    assert(h == 1 && !strcmp(key, "profile"));
    writes++;
    if (set_error) return set_error;
    saved_id = value; return ESP_OK;
}
static int nvs_commit(nvs_handle_t h) { assert(h == 1); commits++; return commit_error; }
#if PT_BOARD_UNIFIED
static void vTaskDelay(int ticks) { (void)ticks; abort(); }
#endif
#endif
"""

COMMAND_TEST = r"""
typedef struct { int unused; } tank_t;
static int tank_saves, restarts;
static bool tank_save_ok;
static bool progression_save(tank_t *t) {
    assert(t);
    tank_saves++;
    return tank_save_ok;
}
static void esp_restart(void) { restarts++; }
static void hardware_command(tank_t *t, int argc, char **argv) {
    const char *c = argv[0];
    /* ACTUAL_COMMAND */
}
"""

TEST = r"""
int main(int argc, char **argv) {
    assert(argc == 2);
    int scenario = atoi(argv[1]);
    read_error = scenario == 0 || scenario == 4 || scenario == 7 || scenario == 9 || scenario == 11 || scenario == 13 ? ESP_ERR_NVS_NOT_FOUND :
                 scenario == 3 ? 7 : ESP_OK;
    saved_id = scenario == 2 ? 99 : scenario == 5 ? 2 : scenario == 6 ? 3 : scenario == 8 ? 4 : scenario == 10 ? 5 : scenario == 12 ? 6 : 1;
    bool result = board_hardware_init();
    bool expected = scenario != 3;
#if !PT_BOARD_UNIFIED
    expected = scenario == 0 || scenario == 4 || scenario == 7 || scenario == 9 || scenario == 11 || scenario == 13 ||
               (scenario == 1 && !PT_BOARD_ELEGOO) ||
               (scenario == 5 && PT_BOARD_ELEGOO);
#endif
    assert(result == expected);
    if (!expected) {
        assert(!board_hardware_current() && errors == 1);
        return 0;
    }
    const board_hardware_t *hardware = board_hardware_current();
    assert(hardware);
#if PT_BOARD_UNIFIED
    unsigned expected_id = scenario == 12 || scenario == 13 ? 6 : scenario == 10 || scenario == 11 ? 5 : scenario == 8 || scenario == 9 ? 4 : scenario == 6 || scenario == 7 ? 3 : scenario == 0 || scenario == 2 || scenario == 4 || scenario == 5 ? 2 : 1;
    assert(hardware->id == expected_id);
    assert(writes == (scenario == 0 || scenario == 2 || scenario == 4 || scenario == 7 || scenario == 9 || scenario == 11 || scenario == 13 ? 1 : 0));
    assert(commits == writes);
    if (scenario == 4) assert(errors == 2);
#else
    assert(hardware->id == board_hardware_build_default());
    assert(!writes && !commits && !save_error);
#endif
    assert(hardware->has_ldr == (hardware->id != BOARD_HARDWARE_ELEGOO));
    assert(hardware->led_red_pin == (hardware->has_ldr ? 4 : 22));
    assert(hardware->audio_enable_pin == (hardware->has_ldr ? -1 : 4));
    assert(hardware->panel_mirror_columns ==
           (hardware->id == BOARD_HARDWARE_ELEGOO || hardware->id == BOARD_HARDWARE_CYD_ILI9341 ||
            hardware->id == BOARD_HARDWARE_CYD_ILI9341_V2));
    assert(hardware->default_touch_flip_x == (hardware->id == BOARD_HARDWARE_ELEGOO));
    assert(board_hardware_uses_ili9341(hardware) ==
           (hardware->id == BOARD_HARDWARE_ELEGOO || hardware->id == BOARD_HARDWARE_CYD_ILI9341 ||
            hardware->id == BOARD_HARDWARE_CYD_ILI9341_V2));
    assert(board_hardware_panel_bgr(hardware) ==
           (hardware->id != BOARD_HARDWARE_CYD && hardware->id != BOARD_HARDWARE_CYD_ST7789_MODE3));
    assert(board_hardware_panel_mode3(hardware) == (hardware->id == BOARD_HARDWARE_CYD_ST7789_MODE3));
    assert(board_hardware_panel_24mhz(hardware) ==
           (hardware->id == BOARD_HARDWARE_CYD_ST7789_MODE3 || hardware->id == BOARD_HARDWARE_CYD_ILI9341 ||
            hardware->id == BOARD_HARDWARE_CYD_ILI9341_V2));
    int old_writes = writes, old_commits = commits;
    assert(!board_hardware_save(99));
    assert(writes == old_writes && commits == old_commits);
    save_error = 7;
    assert(!board_hardware_save(hardware->id));
    assert(writes == old_writes && commits == old_commits);
    save_error = 0;
    set_error = 7;
    assert(!board_hardware_save(hardware->id));
    assert(writes == old_writes + 1 && commits == old_commits);
    set_error = 0;
    commit_error = 7;
    assert(!board_hardware_save(hardware->id));
    assert(writes == old_writes + 2 && commits == old_commits + 1);
    commit_error = 0;
    assert(board_hardware_save(hardware->id));
    assert(writes == old_writes + 3 && commits == old_commits + 2);
    assert(board_hardware_current() == hardware);
#if !PT_BOARD_UNIFIED
    assert(!board_hardware_save(hardware->id == 1 ? 2 : 1));
    assert(writes == old_writes + 3 && commits == old_commits + 2);
#endif
    tank_t tank = {0};
    char *query[] = {"hardware"};
    char *invalid[] = {"hardware", "unknown"};
    char *extra[] = {"hardware", "cyd", "extra"};
    char *select[] = {"hardware", hardware->id == BOARD_HARDWARE_CYD ? "cyd" :
                      hardware->id == BOARD_HARDWARE_ELEGOO ? "esp32-32e" :
                      hardware->id == BOARD_HARDWARE_CYD_ST7789_BGR ? "cyd-st7789-bgr" :
                      hardware->id == BOARD_HARDWARE_CYD_ILI9341 ? "cyd-ili9341" :
                      hardware->id == BOARD_HARDWARE_CYD_ST7789_MODE3 ? "cyd-st7789-m3" : "cyd-ili9341-v2"};
    old_writes = writes;
    hardware_command(NULL, 1, query);
    hardware_command(&tank, 2, invalid);
    hardware_command(&tank, 3, extra);
    hardware_command(NULL, 2, select);
    assert(!tank_saves && !restarts && writes == old_writes);
    hardware_command(&tank, 2, select);
    assert(tank_saves == 1 && !restarts && writes == old_writes);
    tank_save_ok = true;
    save_error = 7;
    hardware_command(&tank, 2, select);
    assert(tank_saves == 2 && !restarts && writes == old_writes);
    save_error = 0;
    hardware_command(&tank, 2, select);
    assert(tank_saves == 3 && restarts == 1 && writes == old_writes + 1);
}
"""

DISPLAY_TEST = r"""
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "board_hardware.h"

#define CYD_PIN_LCD_BL 21
#define CYD_PIN_LCD_SCLK 14
#define CYD_PIN_LCD_MOSI 13
#define CYD_PIN_LCD_DC 2
#define CYD_PIN_LCD_CS 15
#define CYD_PIN_LCD_RST -1
#define CYD_STRIPE_BYTES 1024
#define CYD_PANEL_W 320
#define CYD_PANEL_H 240
#define TANK_W 240
#define TANK_H 180
#define GPIO_MODE_OUTPUT 1
#define SPI2_HOST 2
#define SPI_DMA_CH_AUTO 0
#define MALLOC_CAP_DMA 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4
#define LCD_RGB_ELEMENT_ORDER_BGR 1
#define LCD_RGB_ELEMENT_ORDER_RGB 0
#define LEDC_LOW_SPEED_MODE 0
#define LEDC_TIMER_0 0
#define LEDC_TIMER_8_BIT 8
#define LEDC_AUTO_CLK 0
#define LEDC_CHANNEL_0 0
#define ESP_ERROR_CHECK(call) assert((call) == 0)
#define ESP_LOGE(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define ILI9341_PANEL_BUS_SPI_CONFIG(sclk, mosi, size) ((spi_bus_config_t){0})
typedef struct { int unused; } spi_bus_config_t;
typedef int esp_lcd_spi_bus_handle_t;
typedef int esp_lcd_panel_io_handle_t;
typedef struct {
    int dc_gpio_num, cs_gpio_num, pclk_hz, lcd_cmd_bits, lcd_param_bits;
    int spi_mode, trans_queue_depth;
    void *on_color_trans_done;
} esp_lcd_panel_io_spi_config_t;
typedef struct { const int *init_cmds; size_t init_cmds_size; } ili9341_vendor_config_t;
typedef struct {
    int reset_gpio_num, rgb_ele_order, bits_per_pixel;
    void *vendor_config;
} esp_lcd_panel_dev_config_t;
typedef struct { int speed_mode, timer_num, duty_resolution, freq_hz, clk_cfg; } ledc_timer_config_t;
typedef struct { int gpio_num, speed_mode, channel, timer_sel, duty; } ledc_channel_config_t;
static const int cyd_init_commands[] = {1}, elegoo_init_commands[] = {2};
static const board_hardware_t *hardware;
static int panel_driver, invert_value = -1, mirror_value = -1, on_value = -1;
static int s_panel, s_flush_done;
static void *s_stripe;
static uint8_t s_brightness = 255;
static bool s_backlight_ready;
static void *on_color_trans_done;
const board_hardware_t *board_hardware_current(void) { return hardware; }
static int gpio_set_direction(int pin, int mode) { assert(pin == 21 && mode == 1); return 0; }
static int gpio_set_level(int pin, int value) { assert(pin == 21 && value == 0); return 0; }
static int spi_bus_initialize(int host, const spi_bus_config_t *bus, int dma) {
    assert(host == 2 && bus && dma == 0); return 0;
}
static void *heap_caps_malloc(int bytes, int caps) {
    static int memory;
    assert(bytes == CYD_STRIPE_BYTES && caps == 7); return &memory;
}
static int xSemaphoreCreateBinary(void) { return 1; }
static int esp_lcd_new_panel_io_spi(int host, const esp_lcd_panel_io_spi_config_t *cfg, int *io) {
    assert(host == 2 && cfg->dc_gpio_num == 2 && cfg->cs_gpio_num == 15);
    assert(cfg->spi_mode == (hardware->id == BOARD_HARDWARE_CYD_ST7789_MODE3 ? 3 : 0));
    assert(cfg->pclk_hz == (hardware->id >= BOARD_HARDWARE_CYD_ILI9341 ? 24000000 : 40000000));
    *io = 1; return 0;
}
static int esp_lcd_new_panel_ili9341(int io, const esp_lcd_panel_dev_config_t *cfg, int *panel) {
    assert(io == 1 && cfg->vendor_config && cfg->bits_per_pixel == 16);
    const ili9341_vendor_config_t *vendor = cfg->vendor_config;
    const int *expected = hardware->id == BOARD_HARDWARE_ELEGOO ? elegoo_init_commands :
                          hardware->id == BOARD_HARDWARE_CYD || hardware->id == BOARD_HARDWARE_CYD_ST7789_BGR ?
                          cyd_init_commands : NULL;
    assert(vendor->init_cmds == expected);
    assert(cfg->rgb_ele_order == (hardware->id == BOARD_HARDWARE_CYD ? 0 : 1));
    panel_driver = 1; *panel = 1; return 0;
}
static int esp_lcd_new_panel_st7789(int io, const esp_lcd_panel_dev_config_t *cfg, int *panel) {
    assert(io == 1 && !cfg->vendor_config && cfg->rgb_ele_order == 0 && cfg->bits_per_pixel == 16);
    panel_driver = 2; *panel = 1; return 0;
}
static int esp_lcd_panel_reset(int panel) { assert(panel == 1); return 0; }
static int esp_lcd_panel_init(int panel) { assert(panel == 1); return 0; }
static int esp_lcd_panel_io_tx_param(int io, int cmd, const void *data, int len) {
    assert(io == 1 && (cmd == 0x38 || cmd == 0x13) && !data && !len); return 0;
}
static int esp_lcd_panel_invert_color(int panel, bool invert) { assert(panel == 1); invert_value = invert; return 0; }
static int esp_lcd_panel_swap_xy(int panel, bool swap) { assert(panel == 1 && !swap); return 0; }
static int esp_lcd_panel_mirror(int panel, bool x, bool y) {
    assert(panel == 1 && !y); mirror_value = x; return 0;
}
static int esp_lcd_panel_disp_on_off(int panel, bool on) { assert(panel == 1); on_value = on; return 0; }
static int ledc_timer_config(const ledc_timer_config_t *cfg) { assert(cfg); return 0; }
static int ledc_channel_config(const ledc_channel_config_t *cfg) { assert(cfg); return 0; }
static void display_port_set_brightness(uint8_t value) { assert(value == 255); }

/* ACTUAL_DISPLAY_INIT */

int main(void) {
    for (unsigned id = 1; id <= 6; id++) {
        hardware = board_hardware_lookup(id);
        assert(hardware && display_port_init());
        assert(panel_driver == (id == BOARD_HARDWARE_CYD_ST7789_MODE3 ? 2 : 1));
        assert(invert_value == (id == BOARD_HARDWARE_CYD_ILI9341_V2));
        assert(mirror_value == (id == BOARD_HARDWARE_ELEGOO ||
                                id == BOARD_HARDWARE_CYD_ILI9341 ||
                                id == BOARD_HARDWARE_CYD_ILI9341_V2));
        assert(on_value == 1 && s_backlight_ready);
    }
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="cc")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    with tempfile.TemporaryDirectory(prefix="board-hardware-test-") as directory:
        folder = Path(directory)
        for name in ("esp_log.h", "nvs.h", "freertos/FreeRTOS.h", "freertos/task.h"):
            path = folder / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text('#include "mock.h"\n')
        (folder / "mock.h").write_text(MOCK)
        test = folder / "test.c"
        source = root / "firmware" / "main" / "board_hardware_esp.c"
        director = (root / "firmware" / "main" / "director.c").read_text()
        command_branch = director.split('    if (!strcmp(c, "hardware")) {', 1)[1]
        command_branch = '    if (!strcmp(c, "hardware")) {' + command_branch.split('    if (!strcmp(c, "sd"))', 1)[0]
        test.write_text('#include "mock.h"\n#include "' + source.as_posix() + '"\n' +
                        COMMAND_TEST.replace("/* ACTUAL_COMMAND */", command_branch) + TEST)
        command = [args.cc]
        if Path(args.cc).stem.lower() == "zig":
            command.append("cc")
        for elegoo, unified in ((0, 0), (1, 0), (0, 1)):
            exe = folder / f"profile-{elegoo}-{unified}.exe"
            subprocess.run(command + ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                      "-DPT_RUNTIME_HARDWARE=1", f"-DPT_BOARD_ELEGOO={elegoo}",
                                      f"-DPT_BOARD_UNIFIED={unified}", "-I" + str(folder),
                                      "-I" + str(root / "common"), str(test), "-o", str(exe)], check=True)
            for scenario in range(14):
                serial_input = "hardware esp32-32e\n"
                if scenario == 4:
                    serial_input = "hardware unknown\n" + "x" * 80 + "\nhardware elegoo\n"
                if scenario == 7:
                    serial_input = "hardware cyd-st7789-bgr\n"
                if scenario == 9:
                    serial_input = "hardware cyd-ili9341\n"
                if scenario == 11:
                    serial_input = "hardware cyd-st7789-m3\n"
                if scenario == 13:
                    serial_input = "hardware cyd-ili9341-v2\n"
                subprocess.run([str(exe), str(scenario)], input=serial_input, text=True, check=True)
        display_source = (root / "firmware" / "main" / "display_port_cyd.c").read_text()
        init = "bool display_port_init(void) {" + display_source.split("bool display_port_init(void) {", 1)[1].split(
            "bool display_port_pipeline_init(void)", 1)[0]
        display_test = folder / "display_test.c"
        display_test.write_text(DISPLAY_TEST.replace("/* ACTUAL_DISPLAY_INIT */", init))
        display_exe = folder / "display_test.exe"
        subprocess.run(command + ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                  "-DPT_BOARD_UNIFIED=1", "-DPT_RUNTIME_HARDWARE=1", "-I" + str(root / "common"),
                                  str(display_test), "-o", str(display_exe)], check=True)
        subprocess.run([str(display_exe)], check=True)
        print("PASS: profiles, provisioning, invalid commands/IDs, NVS read/write/commit failures, aquarium-save-first recovery")
        print("PASS: actual LCD initialization selects the expected driver, SPI, colors and orientation for each profile")


if __name__ == "__main__":
    main()
