#ifndef BOARD_HARDWARE_H
#define BOARD_HARDWARE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    BOARD_HARDWARE_CYD = 1,
    BOARD_HARDWARE_ELEGOO = 2,
    BOARD_HARDWARE_CYD_ST7789_BGR = 3,
    BOARD_HARDWARE_CYD_ILI9341 = 4,
    BOARD_HARDWARE_CYD_ST7789_MODE3 = 5,
    BOARD_HARDWARE_CYD_ILI9341_V2 = 6,
} board_hardware_id_t;

typedef struct {
    board_hardware_id_t id;
    const char *name;
    bool has_ldr;
    int led_red_pin;
    int audio_enable_pin;
    bool panel_mirror_columns;
    bool default_touch_flip_x;
} board_hardware_t;

static inline const board_hardware_t *board_hardware_lookup(unsigned id) {
    static const board_hardware_t cyd = {
        BOARD_HARDWARE_CYD, "cyd2432s028", true, 4, -1, false, false,
    };
    static const board_hardware_t elegoo = {
        BOARD_HARDWARE_ELEGOO, "elegoo28", false, 22, 4, true, true,
    };
    static const board_hardware_t cyd_st7789_bgr = {
        BOARD_HARDWARE_CYD_ST7789_BGR, "cydst7789bgr", true, 4, -1, false, false,
    };
    static const board_hardware_t cyd_ili9341 = {
        BOARD_HARDWARE_CYD_ILI9341, "cydili9341", true, 4, -1, true, false,
    };
    static const board_hardware_t cyd_st7789_mode3 = {
        BOARD_HARDWARE_CYD_ST7789_MODE3, "cydst7789m3", true, 4, -1, false, false,
    };
    static const board_hardware_t cyd_ili9341_v2 = {
        BOARD_HARDWARE_CYD_ILI9341_V2, "cydili9341v2", true, 4, -1, true, false,
    };
    switch (id) {
    case BOARD_HARDWARE_CYD: return &cyd;
    case BOARD_HARDWARE_ELEGOO: return &elegoo;
    case BOARD_HARDWARE_CYD_ST7789_BGR: return &cyd_st7789_bgr;
    case BOARD_HARDWARE_CYD_ILI9341: return &cyd_ili9341;
    case BOARD_HARDWARE_CYD_ST7789_MODE3: return &cyd_st7789_mode3;
    case BOARD_HARDWARE_CYD_ILI9341_V2: return &cyd_ili9341_v2;
    default: return 0;
    }
}

static inline bool board_hardware_uses_ili9341(const board_hardware_t *hardware) {
    return hardware->id == BOARD_HARDWARE_ELEGOO || hardware->id == BOARD_HARDWARE_CYD_ILI9341 ||
           hardware->id == BOARD_HARDWARE_CYD_ILI9341_V2;
}

static inline bool board_hardware_panel_bgr(const board_hardware_t *hardware) {
    return hardware->id != BOARD_HARDWARE_CYD && hardware->id != BOARD_HARDWARE_CYD_ST7789_MODE3;
}

static inline bool board_hardware_panel_mode3(const board_hardware_t *hardware) {
    return hardware->id == BOARD_HARDWARE_CYD_ST7789_MODE3;
}

static inline bool board_hardware_panel_24mhz(const board_hardware_t *hardware) {
    return board_hardware_panel_mode3(hardware) || hardware->id == BOARD_HARDWARE_CYD_ILI9341 ||
           hardware->id == BOARD_HARDWARE_CYD_ILI9341_V2;
}

static inline board_hardware_id_t board_hardware_build_default(void) {
#if PT_BOARD_UNIFIED
    return (board_hardware_id_t)0;
#elif PT_BOARD_ELEGOO
    return BOARD_HARDWARE_ELEGOO;
#else
    return BOARD_HARDWARE_CYD;
#endif
}

#if PT_RUNTIME_HARDWARE
const board_hardware_t *board_hardware_current(void);
bool board_hardware_init(void);
bool board_hardware_save(unsigned id);
#else
static inline const board_hardware_t *board_hardware_current(void) {
    return board_hardware_lookup(board_hardware_build_default());
}
#endif

#endif
