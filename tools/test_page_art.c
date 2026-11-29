/* Including the renderer lets the test check private page helpers directly. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <limits.h>
#include <string.h>
#include "../common/update.h"
#include "../common/advisor.h"
#include "../common/render.c"

static uint16_t pixels[448 * 368];
static uint16_t full_frame[320 * 240];
static uint16_t tile_frame[320 * 240 + 2];
static uint16_t repeated[320 * 240];
static uint16_t icon_bank[128 * 1024];
static size_t icon_bank_bytes;
static tank_t help_tank;

void menu_test_story_prompt(int end, bool complete, int bottom) {
    int glyph_height = (7 * PAGE_H + TANK_H - 1) / TANK_H;
    assert(complete && glyph_height < 20 && end - 20 + glyph_height < bottom);
}

static const char *menu_screen;
static int menu_errors, menu_screens, menu_width;
static struct { int x, y, w, h; char text[128]; } menu_texts[160];
static int menu_text_count;
/* The last opaque panel the page drew. A menu's text must sit inside it: the
 * BORN WITH line once ran 35 characters past both borders of the 384 px
 * family panel, and nothing caught it because the page itself is wider. */
static struct { int x, y, w, h; bool set; } menu_panel;
void menu_test_panel(int x, int y, int w, int h) {
    if (menu_screen && w >= 300 && h >= 100) {
        menu_text_count = 0;
        menu_panel.x = x; menu_panel.y = y; menu_panel.w = w; menu_panel.h = h; menu_panel.set = true;
    }
}
void menu_test_text(int x, int y, int scale, const char *text) {
    if (!menu_screen || !*text) return;
    int w = text_w(text, scale), h = scale == 1 ? (7 * PAGE_H + TANK_H - 1) / TANK_H : 7 * scale;
    if (x < 0 || x + w > PAGE_W || y < 0 || y + h > PAGE_H) {
        fprintf(stderr, "MENU %d %s: clipped text (%d,%d %dx%d): %s\n", TANK_W, menu_screen, x, y, w, h, text);
        menu_errors++;
    }
    if (menu_panel.set && (x < menu_panel.x || x + w > menu_panel.x + menu_panel.w)) {
        fprintf(stderr, "MENU %d %s: text runs outside the panel (%d,%d %dx%d in %d,%d %dx%d): %s\n",
                TANK_W, menu_screen, x, y, w, h, menu_panel.x, menu_panel.y, menu_panel.w, menu_panel.h, text);
        menu_errors++;
    }
    for (int i = 0; i < menu_text_count; i++) {
        if (x < menu_texts[i].x + menu_texts[i].w && x + w > menu_texts[i].x &&
            y < menu_texts[i].y + menu_texts[i].h && y + h > menu_texts[i].y) {
            fprintf(stderr, "MENU %d %s: text overlap: %s (%d,%d %dx%d) / %s (%d,%d %dx%d)\n", TANK_W, menu_screen,
                    menu_texts[i].text, menu_texts[i].x, menu_texts[i].y, menu_texts[i].w, menu_texts[i].h,
                    text, x, y, w, h);
            menu_errors++;
        }
    }
    assert(menu_text_count < 160);
    int i = menu_text_count++;
    menu_texts[i].x = x; menu_texts[i].y = y; menu_texts[i].w = w; menu_texts[i].h = h;
    snprintf(menu_texts[i].text, sizeof menu_texts[i].text, "%s", text);
}
void menu_test_button(int x, int y, int w, int h, const char *label, int scale) {
    if (!menu_screen) return;
    if (x < 0 || y < 0 || x + w > PAGE_W || y + h > PAGE_H ||
        text_w(label, scale) > w - 8 || 7 * scale > h - 4) {
        fprintf(stderr, "MENU %d %s: button label/bounds (%d,%d %dx%d): %s\n", TANK_W, menu_screen, x, y, w, h, label);
        menu_errors++;
    }
}
void menu_test_paragraph(int start, int end, bool complete) {
    if (!menu_screen || strncmp(menu_screen, "help-topic-", 11)) return;
    int glyph_height = (7 * PAGE_H + TANK_H - 1) / TANK_H;
    int limit = start == 120 ? 222 : 324;
    if (!complete || end - 16 + glyph_height > limit) {
        fprintf(stderr, "MENU %d %s: Help paragraph exceeds %d or loses text\n", TANK_W, menu_screen, limit);
        menu_errors++;
    }
}
static void menu_begin(const char *name) {
    assert(TANK_W == menu_width);
    menu_screen = name; menu_text_count = 0; menu_panel.set = false;
}
static void menu_update_tap(int x, int y) {
    update_touch(render_frame_x(x), render_frame_y(y), true);
    update_touch(render_frame_x(x), render_frame_y(y), false);
}
static void menu_network_wait(void) {
    extern void net_sim_advance(float dt);
    for (int i = 0; i < 24; i++) { net_sim_advance(.25f); update_tick(.25f); }
}
static void menu_end(const char *gallery) {
    menu_screens++;
    if (gallery) {
        char path[1024]; snprintf(path, sizeof path, "%s/menu-%s-%d.raw", gallery, menu_screen, TANK_W);
        FILE *file = fopen(path, "wb"); assert(file);
        assert(fwrite(full_frame, 2, (size_t)TANK_W * TANK_H, file) == (size_t)TANK_W * TANK_H);
        assert(!fclose(file));
    }
    menu_screen = NULL;
}
static void check_boot_logo(const char *gallery) {
    memset(full_frame, 0, (size_t)TANK_W * TANK_H * sizeof *full_frame);
    render_tile(0, 0); render_region(0, 0);
    render_boot_logo(full_frame, TANK_W);
    int gold = 0, fish = 0;
    for (int i = 0; i < TANK_W * TANK_H; i++) {
        gold += full_frame[i] == rgb565(0xf4c430, 1);
        fish += full_frame[i] == rgb565(0xff725c, 1);
    }
    uint16_t water = full_frame[(TANK_H * 20 / 96) * TANK_W + TANK_W * 26 / 128];
    unsigned red = (water >> 11) & 31, green = (water >> 5) & 63, blue = water & 31;
    assert(full_frame[0] == rgb565(0x031015, 1));
    assert(gold > TANK_W * TANK_H / 8 && fish > 40 && blue > red && green > red);
    if (gallery) {
        char path[1024];
        snprintf(path, sizeof path, "%s/boot-logo-%d.raw", gallery, TANK_W);
        FILE *file = fopen(path, "wb"); assert(file);
        assert(fwrite(full_frame, 2, (size_t)TANK_W * TANK_H, file) == (size_t)TANK_W * TANK_H);
        assert(!fclose(file));
    }
}
static void check_menu_layout(const char *gallery) {
    menu_width = TANK_W;
    tank_t t = {0}; tank_init(&t, 77); tank_new_population(&t);
    t.companion.display_compact = TANK_W == 320;
    t.aquariums.clock_theme = CLOCK_COMPACT;
    t.sd_balance = 100000; t.journal.xp = 20000;
    snprintf(t.fish[0].name, sizeof t.fish[0].name, "WIDEWWW");
    char name[64];
    for (int category = 0; category < 5; category++) {
        for (int p = 0; p < 1; p++) {
            render_life_open(); g_home_category = category; g_home_page = p;
            snprintf(name, sizeof name, "home-%d-%d", category, p); menu_begin(name);
            render_life(&t, full_frame, TANK_W); menu_end(gallery);
        }
    }
    for (int section = 0; section <= 6; section++) {
        if (section == 2 || section == 3) continue;
        render_settings_open(); g_settings_section = section;
        render_backup_status(section == 6 ? "UPDATES: WI-FI OR SD CARD" : "", false);
        snprintf(name, sizeof name, "settings-%d", section); menu_begin(name);
        render_settings(&t, full_frame, TANK_W, 100); menu_end(gallery);
    }
    render_settings_open(); g_settings_section = 1;
    render_set_rotation(true);
    render_backup_status("ROTATION SAVED", false);
    menu_begin("settings-rotated");
    render_settings(&t, full_frame, TANK_W, 100); menu_end(gallery);
    render_set_rotation(false);
    for (int p = CLOCK_MENU; p <= CLOCK_TIME; p++) {
        render_settings_open(); g_clock_settings = true; g_clock_page = p;
        render_backup_status("", false);
        snprintf(name, sizeof name, "clock-%d", p); menu_begin(name);
        render_settings(&t, full_frame, TANK_W, 100); menu_end(gallery);
    }
    for (int section = COMPANION_SECTION_CARE; section <= COMPANION_SECTION_FOOD; section++) {
        if (section == 17) continue;
        companion_open_section(section);
        snprintf(name, sizeof name, "companion-%d", section); menu_begin(name);
        companion_render(&t, full_frame, TANK_W); menu_end(gallery);
    }
    {   /* Creative shows every better diet as FREE, not a price it cannot pay. */
        tank_t food = t;
        food.profile = (profile_state_t){.marker = 0x50524631u, .version = 1,
            .mode = GAME_MODE_CREATIVE, .chosen = 1, .reserved = 2};
        food.creative = (creative_state_t){0x43525631u, 1, 1, 0};
        assert(progression_creative(&food));
        food.progression.food_tier = PROGRESSION_FOOD_BASE;
        companion_open_section(COMPANION_SECTION_FOOD);
        menu_begin("companion-food-creative");
        companion_render(&food, full_frame, TANK_W); menu_end(gallery);
        food.progression.food_tier = PROGRESSION_FOOD_PREMIUM;
        menu_begin("companion-food-creative-owned");
        companion_render(&food, full_frame, TANK_W); menu_end(gallery);
        companion_open_section(COMPANION_SECTION_FOOD);
    }
    fish_lineage_t lineage_before = t.story.active[0];
    t.story.active[0].mutation = GENE_MUTANT_PATTERN | GENE_MUTANT_TRAIT | GENE_MUTANT_COLOR;
    t.story.active[0].traits = 0x77;
    t.story.active[0].color2 = 1;
    t.story.active[0].pattern2 = 2;
    companion_open_section(COMPANION_SECTION_GENES);
    menu_begin("genes-all-mutations");
    companion_render(&t, full_frame, TANK_W); menu_end(gallery);
    t.story.active[0] = lineage_before;
    companion_open_section(COMPANION_SECTION_HELP);
    companion_tap(&t, render_frame_x(120), render_frame_y(96));
    assert(companion_current_section() == COMPANION_SECTION_HELP_TOPIC);
    for (int topic = 0; topic < companion_help_topic_count(); topic++) {
        snprintf(name, sizeof name, "help-topic-%d", topic); menu_begin(name);
        companion_render(&t, full_frame, TANK_W); menu_end(gallery);
        companion_tap(&t, render_frame_x(340), render_frame_y(336));
    }
    companion_open_section(COMPANION_SECTION_SYMBOLS);
    for (int p = 0; p < 3; p++) {
        snprintf(name, sizeof name, "symbol-guide-%d", p); menu_begin(name);
        companion_render(&t, full_frame, TANK_W); menu_end(gallery);
        for (int y = 0; y < TANK_H; y += 17) {
            int height = TANK_H - y < 17 ? TANK_H - y : 17;
            memset(tile_frame, 0, sizeof tile_frame);
            render_tile(y, height);
            companion_render(&t, tile_frame, TANK_W);
            assert(!memcmp(tile_frame, full_frame + y * TANK_W, (size_t)height * TANK_W * 2));
        }
        render_tile(0, 0);
        companion_tap(&t, render_frame_x(330), render_frame_y(326));
    }
    render_set_card_cache(NULL);
    for (int known = 0; known < 2; known++) {
        t.fish[0].ms_bits = known ? MS_FIRST_DART | MS_FIRST_FOLLOW | MS_INSPECTED : 0;
        memset(full_frame, 0, sizeof full_frame);
        snprintf(name, sizeof name, "fish-card-%d", known); menu_begin(name);
        render_stats_card(&t, 0, full_frame, TANK_W); menu_end(gallery);
        for (int y = 0; y < TANK_H; y += 17) {
            int height = TANK_H - y < 17 ? TANK_H - y : 17;
            memset(tile_frame, 0, sizeof tile_frame);
            render_tile(y, height);
            render_stats_card(&t, 0, tile_frame, TANK_W);
            assert(!memcmp(tile_frame, full_frame + y * TANK_W, (size_t)height * TANK_W * 2));
        }
        render_tile(0, 0);
    }
    if (gallery) for (int theme = CLOCK_COMPACT; theme < CLOCK_THEME_COUNT; theme++)
        for (int size = 0; size < CLOCK_SIZE_COUNT; size++) {
            t.aquariums.clock_theme = (uint8_t)theme;
            t.aquariums.clock_layout = clock_layout_set_size(0, size);
            memset(full_frame, 0, sizeof full_frame);
            render_clock_overlay(&t, full_frame, TANK_W, INT64_C(1735745662));
            snprintf(name, sizeof name, "face-%d-size-%d", theme, size);
            menu_screen = name; menu_end(gallery);
        }
    render_aquariums_open(&t);
    for (int pick = -1; pick <= 1; pick++) {
        g_aquarium_pick = pick;
        snprintf(name, sizeof name, "aquariums-%d", pick); menu_begin(name);
        render_aquariums(&t, full_frame, TANK_W); menu_end(gallery);
    }
    render_bank_open();
    for (int tab = 0; tab < 2; tab++) {
        g_bank_tab = tab;
        snprintf(name, sizeof name, "bank-%d", tab); menu_begin(name);
        render_bank(&t, full_frame, TANK_W); menu_end(gallery);
    }
    for (int tab = 0; tab < 3; tab++) {
        render_journal_open_section(tab);
        snprintf(name, sizeof name, "journal-%d", tab); menu_begin(name);
        render_journal(&t, full_frame, TANK_W); menu_end(gallery);
    }
    uint32_t game_menus[3];
    for (int p = 0; p < 3; p++) {
        for (int game = 0; game < 6; game++) {
            t.games.best[game] = t.games_extra.best[game] = t.companion.game_best[game] = UINT16_MAX;
            t.games.rounds[game] = t.games_extra.rounds[game] = t.companion.game_rounds[game] = UINT16_MAX;
        }
        render_games_open();
        snprintf(name, sizeof name, "games-%d", p); menu_begin(name);
        render_games(&t, full_frame, TANK_W); menu_end(gallery);
        uint32_t hash = 2166136261u;
        for (int i = 0; i < TANK_W * TANK_H; i++) hash = (hash ^ full_frame[i]) * 16777619u;
        for (int i = 0; i < p; i++) assert(hash != game_menus[i]);
        game_menus[p] = hash;
        g_game.page = GAME_RECORDS;
        snprintf(name, sizeof name, "records-%d", p); menu_begin(name);
        render_games(&t, full_frame, TANK_W); menu_end(gallery);
        render_games_tap(&t, render_frame_x(350), render_frame_y(80));
    }
    weather_open(); menu_begin("weather"); weather_render(full_frame, TANK_W, 1); menu_end(gallery);
    menu_begin("updates"); render_updates_page(full_frame, TANK_W); menu_end(gallery);
    render_shop_leave();
    for (int p = 0; p < shp_pages(&t); p++) {
        g_shp_page = p;
        snprintf(name, sizeof name, "shop-%d", p); menu_begin(name);
        render_shop(&t, full_frame, TANK_W); menu_end(gallery);
    }
    for (int slot = 0; slot < DECOR_SLOTS; slot++) {
        g_inventory_item = tank_decor_slot_item(slot);
        snprintf(name, sizeof name, "inventory-item-%d", slot); menu_begin(name);
        render_shop(&t, full_frame, TANK_W); menu_end(gallery);
    }
    render_shop_leave();
    g_shp_modal = SD_SHOP_MUSSEL; menu_begin("mussel");
    render_shop(&t, full_frame, TANK_W); menu_end(gallery);
    render_shop_leave();
    for (int game = 0; game < 18; game++) {
        game_start(game_kinds[game]);
        snprintf(name, sizeof name, "game-help-%d", game); menu_begin(name);
        render_games(&t, full_frame, TANK_W); menu_end(gallery);
        g_game.help = false;
        for (int i = 0; i < 30; i++) render_games_tick(0.05f);
        if (g_game.page != GAME_RESULT) {
            snprintf(name, sizeof name, "game-play-%d", game); menu_begin(name);
            render_games(&t, full_frame, TANK_W); menu_end(gallery);
        }
        game_finish();
        snprintf(name, sizeof name, "game-result-%d", game); menu_begin(name);
        render_games(&t, full_frame, TANK_W); menu_end(gallery);
    }
    companion_open_section(COMPANION_SECTION_MARKET);
    for (int variety = 0; variety < FISH_VARIETY_COUNT; variety++) {
        snprintf(name, sizeof name, "market-stock-%d", variety); menu_begin(name);
        companion_render(&t, full_frame, TANK_W); menu_end(gallery);
        companion_tap(&t, render_frame_x(400), render_frame_y(160));
    }
    companion_open_section(COMPANION_SECTION_CREATURE_MARKET);
    for (int kind = 0; kind < CREATURE_COUNT; kind++) {
        snprintf(name, sizeof name, "creature-market-%d", kind); menu_begin(name);
        companion_render(&t, full_frame, TANK_W); menu_end(gallery);
        companion_tap(&t, render_frame_x(400), render_frame_y(116));
    }
    {   /* Creative buys and removes creatures free, so the page must say so
           instead of quoting a payout it will never pay. */
        tank_t sandbox = t;
        sandbox.profile = (profile_state_t){.marker = 0x50524631u, .version = 1,
            .mode = GAME_MODE_CREATIVE, .chosen = 1, .reserved = 2};
        sandbox.creative = (creative_state_t){0x43525631u, 1, 1, 0};
        assert(progression_creative(&sandbox));
        sandbox.sd_unlocks |= SD_ITEM_SNAIL | SD_ITEM_URCHIN | SD_ITEM_SEAHORSE;
        sandbox.creatures.version = 1;
        for (int stock = 0; stock < CREATURE_STOCK_COUNT; stock++) sandbox.creatures.stock[stock].adults = 1;
        sandbox.companion.creature_colors[CREATURE_SNAIL] = 0x53;
        companion_open_creature(CREATURE_SNAIL);
        menu_begin("creature-market-creative-owned");
        companion_render(&sandbox, full_frame, TANK_W); menu_end(gallery);
        /* The sale page renders the pending quote; this harness has no storage,
         * so it shows the zeroed default (shrimp, 0) - enough to audit the
         * Creative REMOVE layout at both scales. */
        companion_open_section(COMPANION_SECTION_CREATURE_SALE);
        menu_begin("creature-sale-creative");
        companion_render(&sandbox, full_frame, TANK_W); menu_end(gallery);
        sandbox.sd_unlocks &= ~SD_ITEM_SNAIL;
        sandbox.creatures.stock[0].adults = 0;
        companion_open_creature(CREATURE_SNAIL);
        menu_begin("creature-market-creative-empty");
        companion_render(&sandbox, full_frame, TANK_W); menu_end(gallery);
        companion_open_section(COMPANION_SECTION_CREATURE_MARKET);
    }
    static const int trade_pages[2] = {COMPANION_SECTION_CONTRACT, COMPANION_SECTION_AUCTION};
    for (int k = 0; k < 2; k++) {
        static tank_t trade;
        trade = t;
        trade.care.day = 20000 - 20000 % 7 + PROGRESSION_AUCTION_WEEKDAY;
        trade.progression = (progression_state_t){.version = 1, .food_tier = PROGRESSION_FOOD_BASE, .theme_unlocks = 1,
            .variety_unlocks = (uint16_t)((1u << FISH_VARIETY_COUNT) - 1)};
        trade.story.version = trade.story.version ? trade.story.version : 1;
        while (trade.n_fish && trade.n_fish < 4) {
            int n = trade.n_fish++;
            trade.fish[n] = trade.fish[0]; trade.story.active[n] = trade.story.active[0];
            trade.polish.active[n] = trade.polish.active[0]; trade.polish.active[n].id += 900u + (uint32_t)n;
        }
        fish_contract_t order;
        if (trade.n_fish && progression_contract_today(&trade, &order)) {
            int f = trade.n_fish - 1;
            trade.fish[f].variety = (uint8_t)order.variety; trade.fish[f].stage = STAGE_ADULT;
            trade.story.active[f].generation = 2; trade.story.active[f].mutation = 7;
        }
        {
            companion_open_section(trade_pages[k]);
            companion_select_fish(trade.n_fish - 1);
            snprintf(name, sizeof name, "trade-%s", k ? "auction" : "contract"); menu_begin(name);
            companion_render(&trade, full_frame, TANK_W); menu_end(gallery);
            companion_tap(&trade, render_frame_x(200), render_frame_y(310));
            if (companion_current_section() == COMPANION_SECTION_TRADE_CONFIRM) {
                snprintf(name, sizeof name, "trade-%s-confirm", k ? "auction" : "contract"); menu_begin(name);
                companion_render(&trade, full_frame, TANK_W); menu_end(gallery);
                companion_tap(&trade, render_frame_x(330), render_frame_y(288));
                if (k && companion_current_section() == COMPANION_SECTION_AUCTION_RESULT) {
                    menu_begin("trade-auction-result");
                    companion_render(&trade, full_frame, TANK_W); menu_end(gallery);
                }
            }
        }
    }
    setup_begin(&t);
    if (setup_page() == SETUP_PG_MODE) {
        menu_begin("mode-selection"); render_setup(&t, full_frame, TANK_W, 0); menu_end(gallery);
        setup_cancel(&t);
        t.profile = (profile_state_t){.marker = 0x50524631u, .version = 1,
            .mode = GAME_MODE_NORMAL, .chosen = 1, .reserved = 2};
        setup_begin(&t);
    }
    for (int p = 0; p < SETUP_PG_N && setup_active(); p++) {
        render_tank(&t, full_frame, TANK_W);
        snprintf(name, sizeof name, "setup-%d", setup_page()); menu_begin(name);
        render_setup(&t, full_frame, TANK_W, 0); menu_end(gallery);
        int pg = setup_page();
        bool top = pg == SETUP_PG_BUBBLES || pg == SETUP_PG_NAME_A || pg == SETUP_PG_NAME_B ||
                   pg == SETUP_PG_LOOK_A || pg == SETUP_PG_LOOK_B;
        int next_x = top ? SETUP_TOP_NEXT_X : pg == SETUP_PG_WELCOME ? SETUP_MID_X : SETUP_NEXT_X;
        setup_activate(&t, setup_hit(render_frame_x(next_x + 10),
                                    render_frame_y((top ? SETUP_TOP_BTN_Y : SETUP_BTN_Y) + 10)));
        assert(!setup_active() || setup_page() != pg);
    }
    setup_cancel(&t);
    setup_begin_customize(&t, 0); render_tank(&t, full_frame, TANK_W); menu_begin("fish-customize");
    render_setup(&t, full_frame, TANK_W, 0); menu_end(gallery); setup_cancel(&t);
    setup_begin_rename(&t, 0); render_tank(&t, full_frame, TANK_W); menu_begin("fish-rename");
    render_setup(&t, full_frame, TANK_W, 0); menu_end(gallery); setup_cancel(&t);
    setup_begin_place(&t, 9); render_tank(&t, full_frame, TANK_W); menu_begin("decor-place");
    render_setup(&t, full_frame, TANK_W, 0); menu_end(gallery); setup_cancel(&t);
    {   /* scenery and floats move too (2.4): sea glass on the sand, the duck on the surface, and the owned modal's MOVE */
        tank_t owned = t;
        owned.polish.scenery_unlocks |= 1u << (SD_SCENERY_GLASS - SD_SCENERY_FIRST);
        owned.sd_unlocks |= SD_ITEM_DUCK;
        tank_decor_reset(&owned, SD_SCENERY_GLASS); tank_decor_reset(&owned, 29);
        const int pieces[] = {SD_SCENERY_GLASS, 29};   /* 29: the duck float */
        for (int i = 0; i < 2; i++) {
            setup_begin_place(&owned, pieces[i]); assert(setup_is_place());
            render_tank(&owned, full_frame, TANK_W);
            snprintf(name, sizeof name, "scenery-place-%d", i); menu_begin(name);
            render_setup(&owned, full_frame, TANK_W, 0); menu_end(gallery); setup_cancel(&owned);
        }
        g_shp_modal = SD_SCENERY_GLASS; menu_begin("scenery-modal");
        render_shop(&owned, full_frame, TANK_W); menu_end(gallery);
        render_shop_leave();
    }
    render_settings_open(); g_settings_section = 6;
    render_backup_status("PHOTO SAVED: photos/photo-9999.bmp", false);
    menu_begin("screenshot-status"); render_settings(&t, full_frame, TANK_W, 50); menu_end(gallery);
    int value;
    assert(render_settings_tap(render_frame_x(220), render_frame_y(84), &value) == SET_TAP_PHOTO);
    assert(render_settings_tap(render_frame_x(220), render_frame_y(132), &value) == SET_TAP_UPDATES);
    assert(render_settings_tap(render_frame_x(220), render_frame_y(180), &value) == SET_TAP_TOUCH);
    assert(render_settings_tap(render_frame_x(220), render_frame_y(250), &value) == SET_TAP_NONE);
    assert(render_settings_tap(render_frame_x(220), render_frame_y(284), &value) == SET_TAP_WIPE);
    g_settings_section = 4;
    assert(render_settings_tap(render_frame_x(220), render_frame_y(228), &value) == SET_TAP_NONE);
    menu_begin("wipe-confirm"); render_confirm_reset(full_frame, TANK_W, 1); menu_end(gallery);
    for (int p = 0; p < (JOURNAL_THEME_COUNT + 3) / 4; p++) {
        render_journal_open_section(2); g_journal_theme_page = p;
        snprintf(name, sizeof name, "themes-%d", p); menu_begin(name);
        render_journal(&t, full_frame, TANK_W); menu_end(gallery);
    }
    render_journal_open(); g_journal_daily = false; menu_begin("milestone-goals");
    render_journal(&t, full_frame, TANK_W); menu_end(gallery);
    render_aquariums_open(&t); g_aquarium_naming = true;
    memcpy(g_aquarium_draft, "FIFTEEN LETTERS", 16);
    menu_begin("aquarium-name"); render_aquariums(&t, full_frame, TANK_W); menu_end(gallery);
    t.bank_count = FISH_BANK_CAP;
    for (int i = 0; i < FISH_BANK_CAP; i++) {
        memset(&t.bank[i], 0, sizeof t.bank[i]);
        snprintf(t.bank[i].name, sizeof t.bank[i].name, "WIDEWWW");
        t.bank[i].fish.stage = STAGE_ELDER;
        t.bank[i].body = 0xffb155; t.bank[i].accent = 0xeeeeee;
    }
    for (int p = 0; p < (FISH_BANK_CAP + BANK_PER_PAGE - 1) / BANK_PER_PAGE; p++) {
        render_bank_open(); g_bank_page = p;
        snprintf(name, sizeof name, "bank-full-%d", p); menu_begin(name);
        render_bank(&t, full_frame, TANK_W); menu_end(gallery);
    }
    g_bank_pick = 0; menu_begin("bank-detail");
    render_bank(&t, full_frame, TANK_W); menu_end(gallery);
    for (int pending = -1; pending < 1; pending++) {
        g_bank_pending = pending;
        snprintf(name, sizeof name, "bank-confirm-%d", pending); menu_begin(name);
        render_bank(&t, full_frame, TANK_W); menu_end(gallery);
    }
    t.profile.mode = GAME_MODE_CREATIVE;
    t.creative = (creative_state_t){0x43525631u, 1, 1, 0};
    render_aquariums_open(&t); g_aquarium_creative = true;
    menu_begin("creative-fish"); render_aquariums(&t, full_frame, TANK_W); menu_end(gallery);
    g_creative_remove = 0;
    menu_begin("creative-remove"); render_aquariums(&t, full_frame, TANK_W); menu_end(gallery);
    t.profile.mode = GAME_MODE_HARD; memset(&t.creative, 0, sizeof t.creative);
    t.n_fish = 0; render_settings_open_care();
    menu_begin("hard-recovery"); render_settings(&t, full_frame, TANK_W, 50); menu_end(gallery);
    t.n_fish = 2; t.profile.mode = GAME_MODE_NORMAL;
    /* the birth flow's family page, every branch: a bred fry carrying hidden
       alleles and a birth mutation, a bred fry whose parents have been sold,
       and a shop fry with no lineage at all */
    t.story.version = 1;
    t.polish.active[0].id = 11; t.polish.active[1].id = 12;
    static const struct { const char *tag; fish_lineage_t line; } birth_cases[4] = {
        {"birth", {.parent = {11, 12}, .generation = 2, .pattern2 = 3, .color2 = 2, .traits = 0x31,
                   .mutation = GENE_MUTANT_PATTERN | GENE_MUTANT_TRAIT | GENE_MUTANT_COLOR}},
        {"birth-one", {.parent = {12, 0}, .generation = 2, .pattern2 = 3, .color2 = 2, .traits = 0x31}},
        {"birth-sold", {.parent = {900, 901}, .generation = 3}},
        {"birth-shop", {{0}, 0, 0, 0, 0, 0, 0}},
    };
    t.fish[0].traits = 0x01;
    for (int c = 0; c < 4; c++) {
        t.story.active[0] = birth_cases[c].line;
        setup_begin_birth(&t, 0);
        for (int p = 0; p < SETUP_BIRTH_PAGES && setup_active(); p++) {
            render_tank(&t, full_frame, TANK_W);
            snprintf(name, sizeof name, "%s-%d", birth_cases[c].tag, setup_page()); menu_begin(name);
            render_setup(&t, full_frame, TANK_W, 0); menu_end(gallery);
            int pg = setup_page(), x = pg == SETUP_PG_BORN ? SETUP_MID_X :
                pg == SETUP_PG_NAME_NEW ? SETUP_TOP_NEXT_X : SETUP_NEXT_X;
            setup_activate(&t, setup_hit(render_frame_x(x + 10),
                render_frame_y((pg == SETUP_PG_NAME_NEW ? SETUP_TOP_BTN_Y : SETUP_BTN_Y) + 10)));
        }
        setup_cancel(&t);
    }
    t.story.active[0] = (fish_lineage_t){0};
    net_port_creds_forget();
    update_wifi_begin(); menu_begin("wifi-scan-busy");
    render_update(full_frame, TANK_W, 0); menu_end(gallery);
    menu_network_wait(); assert(update_page() == UPD_PG_SCAN);
    menu_begin("wifi-networks"); render_update(full_frame, TANK_W, 0); menu_end(gallery);
    menu_update_tap(160, 74); assert(update_page() == UPD_PG_PASSWORD);
    menu_begin("wifi-keyboard"); render_update(full_frame, TANK_W, 0); menu_end(gallery);
    for (int i = 0; i < 63; i++) menu_update_tap(33, 127);
    menu_begin("wifi-keyboard-full"); render_update(full_frame, TANK_W, .5f); menu_end(gallery);
    assert(strlen(update_typed()) == 63);
    assert(net_port_creds_set("Long-Synthetic-Network-Name-12345", "wrongpass"));
    update_wifi_begin(); menu_begin("wifi-saved");
    render_update(full_frame, TANK_W, 0); menu_end(gallery);
    menu_update_tap(110, 265); menu_network_wait();
    assert(!strcmp(update_message_title(), "NOT ACCEPTED"));
    menu_begin("wifi-rejected"); render_update(full_frame, TANK_W, 0); menu_end(gallery);
    menu_update_tap(330, 265);
    assert(update_page() == UPD_PG_PASSWORD);
    menu_begin("wifi-retype-long-name"); render_update(full_frame, TANK_W, 0); menu_end(gallery);
    net_port_creds_forget();
}

static void page_art_boot(tank_t *t) {
    static bool booted;
    if (!booted) { progression_boot(t); booted = true; }
}

static int inventory_touch(const tank_t *t, float x, float y) {
    return render_shop_tap(t, x * TANK_W / PAGE_W, y * TANK_H / PAGE_H);
}
static void check_inventory_ui(void) {
    bool normal = TANK_W == 320;
    tank_t t; memset(&t, 0, sizeof t); tank_init(&t, 42);
    page_art_boot(&t);
    tank_resolution(normal);
    tank_init(&t, 42); tank_new_population(&t);
    t.companion.display_compact = TANK_W == 320;
    t.sd_balance = 100000;
    t.journal.xp = 20000;
    float resting_x = 0, x, y, crawl; int moving_seconds = 0;
    for (int second = 0; second < 360; second++) {
        t.clock = (float)second;
        mussel_pose(&t, &x, &y, &crawl);
        assert(x >= 20 && x <= TANK_W - 20 && y >= TANK_BOT - 12 && y <= TANK_BOT - 10);
        if (!second) resting_x = x;
        if (second <= 344) assert(x == resting_x && crawl == 0);
        if (crawl) moving_seconds++;
    }
    assert(moving_seconds == 15);
    t.clock = 359.999f; mussel_pose(&t, &x, &y, &crawl);
    float arrival = x;
    t.clock = 360; mussel_pose(&t, &x, &y, &crawl);
    assert(fabsf(arrival - x) < .01f && crawl == 0);
    t.clock = 0;
    render_shop_leave();
    assert(inventory_touch(&t, 180, 77) == SHOP_TAP_NONE && g_inventory_item == -1);
    assert(!progression_inventory_buy(&t, 9));
    assert(progression_buy(&t, 9));
    int row = 0;
    while (shp_item(&t, row) != 9) { row++; assert(row < shp_rows(&t)); }
    g_shp_page = row / SHP_PER_PAGE;
    assert(inventory_touch(&t, 120, SHP_ROW_Y0 + row % SHP_PER_PAGE * SHP_ROW_DY + 10) == SHOP_TAP_KEPT);
    assert(g_inventory_item == 9);
    tank_t before_removed_controls = t;
    assert(inventory_touch(&t, 344, 194) == SHOP_TAP_KEPT);
    assert(inventory_touch(&t, 120, 230) == SHOP_TAP_KEPT);
    assert(inventory_touch(&t, 280, 230) == SHOP_TAP_KEPT);
    assert(!memcmp(&t, &before_removed_controls, sizeof t));
    int action = inventory_touch(&t, 280, 150);
    assert(action == INV_BUY && render_shop_inventory_action(&t, action));
    action = inventory_touch(&t, 120, 150);
    assert(action == INV_PLACE && render_shop_inventory_action(&t, action));
    assert(setup_is_place() && progression_inventory_placed(&t, 9) == 2);
    int copy = -1;
    for (int i = 0; i < DECOR_EXTRA_CAP; i++) if (t.inventory.extra[i].item == 10) copy = i;
    assert(copy >= 0);
    inventory_extra_t before = t.inventory.extra[copy];
    t.inventory.extra[copy].x += 8;
    setup_cancel(&t);
    assert(!memcmp(&before, &t.inventory.extra[copy], sizeof before));
    setup_begin_extra_place(&t, copy);
    tank_t before_cycle = t;
    assert(setup_hit(render_frame_x(360), render_frame_y(SETUP_MIRROR_Y + 12)) == SETUP_HIT_NEXT_PIECE);
    assert(setup_hit(render_frame_x(80), render_frame_y(SETUP_MIRROR_Y + 12)) == SETUP_HIT_PREV_PIECE);
    setup_activate(&t, SETUP_HIT_NEXT_PIECE);
    assert(setup_item() == 9 && setup_place_original());
    setup_activate(&t, SETUP_HIT_PREV_PIECE);
    assert(setup_item() == 9 && !setup_place_original());
    assert(!memcmp(&t, &before_cycle, sizeof t));
    setup_cancel(&t);
    tank_t fixed_cycle = t;
    fixed_cycle.sd_unlocks |= 1u << 22;
    fixed_cycle.profile.owned_items |= UINT64_C(1) << 22;
    tank_decor_set(&fixed_cycle, 22, 123, 1);
    setup_begin_place(&fixed_cycle, 22);
    tank_t before_fixed_cycle = fixed_cycle;
    setup_activate(&fixed_cycle, SETUP_HIT_NEXT_PIECE);
    assert(setup_item() == 9 && setup_place_original());
    setup_activate(&fixed_cycle, SETUP_HIT_PREV_PIECE);
    assert(setup_item() == 22 && setup_place_original());
    assert(!memcmp(&fixed_cycle, &before_fixed_cycle, sizeof fixed_cycle));
    setup_cancel(&fixed_cycle);
    setup_begin_extra_place(&t, copy);
    setup_activate(&t, SETUP_HIT_REMOVE);
    assert(setup_is_place() && progression_inventory_placed(&t, 9) == 2);
    setup_activate(&t, SETUP_HIT_REMOVE);
    assert(!setup_active());
    assert(progression_inventory_stored(&t, 9) == 1 && progression_inventory_placed(&t, 9) == 1);
    assert(inventory_touch(&t, 220, 276) == SHOP_TAP_KEPT);
    action = inventory_touch(&t, 220, 276);
    assert(action == INV_SELL && render_shop_inventory_action(&t, action));
    assert(progression_inventory_stored(&t, 9) == 0);
    assert(inventory_touch(&t, 220, 276) == SHOP_TAP_KEPT && g_shp_sell_armed);
    tank_t before_back = t;
    assert(inventory_touch(&t, 344, 64) == SHOP_TAP_KEPT);
    assert(g_inventory_item == -1 && !g_shp_sell_armed && g_shp_modal == -1);
    assert(!memcmp(&t, &before_back, sizeof t));
    assert(inventory_touch(&t, 120, SHP_ROW_Y0 + row % SHP_PER_PAGE * SHP_ROW_DY + 10) == SHOP_TAP_KEPT);
    assert(g_inventory_item == 9 && !g_shp_sell_armed);
    render_shop_leave();
    assert(inventory_touch(&t, 350, 77) == SHOP_TAP_KEPT && g_shp_modal == -1);
    for (row = 0; row < shp_rows(&t); row++)   /* creatures trade in the Creature Market, not the Decor shop */
        assert(shp_item(&t, row) != SD_SHOP_MUSSEL && shp_item(&t, row) != 5 && shp_item(&t, row) != 1);
    assert(progression_buy(&t, SD_SHOP_MUSSEL));   /* (the fixture is mid-welcome, which pauses creature trades) */
    assert(progression_item_owned(&t, SD_SHOP_MUSSEL) && progression_creature_adults(&t, CREATURE_MUSSEL) == 1);
    t.mussel.generated = t.mussel.bank = 3;
    int wallet = t.sd_balance; uint32_t xp = t.journal.xp;
    progression_tick(&t, 1);
    assert(t.sd_balance == wallet + 3 && t.mussel.bank == 0 && t.journal.xp == xp);
    for (int i = 0; i < t.n_fish; i++) { t.fish[i].hunger = 2; t.fish[i].stress = 0; }
    assert(progression_mussel_healthy(&t));
    assert(!progression_mussel_healthy(NULL));
    t.fish[t.n_fish - 1].hunger = 8.5f;
    assert(!progression_mussel_healthy(&t));
    t.fish[t.n_fish - 1].hunger = 2;
    t.fish[t.n_fish - 1].stress = 7;
    assert(!progression_mussel_healthy(&t));
    t.fish[t.n_fish - 1].stress = NAN;
    assert(!progression_mussel_healthy(&t));
    t.fish[t.n_fish - 1].stress = 0;
    t.fish[t.n_fish - 1].hunger = NAN;
    assert(!progression_mussel_healthy(&t));
    t.fish[t.n_fish - 1].hunger = 2;
    render_tile(0, 0);
    for (int state = 0; state < 8; state++) {
        g_shp_modal = state >= 2 ? SD_SHOP_MUSSEL : -1;
        t.mussel.owned = state != 3;
        t.mussel.generated = state == 4 ? MUSSEL_DAILY_LIMIT : 3;
        t.mussel.bank = state == 5 ? MUSSEL_DAILY_LIMIT : 0;
        t.fish[0].hunger = state == 6 ? 8.5f : 2;
        int residents = t.n_fish;
        if (state == 7) t.n_fish = 0;
        g_inventory_item = state ? -1 : 9;
        render_tile(0, 0);
        render_shop(&t, full_frame, TANK_W);
        for (int y = 0; y < TANK_H; y++) {
            render_tile(y, 1); render_shop(&t, tile_frame + 1, TANK_W);
            assert(!memcmp(tile_frame + 1, full_frame + y * TANK_W, TANK_W * 2));
        }
        render_tile(0, 0);
        t.n_fish = residents;
    }
    /* The sword plant is duplicable: buy a second copy, plant it, and confirm
       the shop reports two placed and the placement page targets the copy. */
    render_shop_leave();
    assert(progression_buy(&t, 0));
    assert(progression_inventory_placed(&t, 0) == 1);
    assert(progression_inventory_buy(&t, 0));
    assert(progression_inventory_place(&t, 0));
    assert(progression_inventory_placed(&t, 0) == 2);
    int sword_copy = -1;
    for (int i = 0; i < DECOR_EXTRA_CAP; i++) if (t.inventory.extra[i].item == 1) sword_copy = i;
    assert(sword_copy >= 0);
    assert(tank_veg_extra_bed(&t, sword_copy) == 4);
    assert(tank_veg_beds(&t) == VEG_BEDS_MAX + 1);
    setup_begin_extra_place(&t, sword_copy);
    assert(setup_is_place() && setup_item() == 0 && !setup_place_original());
    /* the copy's own canopy is a real bed, so the placement page's hit box
       (place_touch_top_copy) follows the copy rather than the primary */
    float copy_top, primary_top;
    tank_veg_bed(&t, 4, NULL, NULL, &copy_top, NULL);
    tank_veg_bed(&t, 3, NULL, NULL, &primary_top, NULL);
    assert(copy_top < TANK_BOT && primary_top < TANK_BOT);
    setup_cancel(&t);
    /* the copy's own inventory page renders and tiles like the primary's */
    render_shop_leave();
    g_inventory_item = 0;
    render_shop(&t, full_frame, TANK_W);
    for (int y = 0; y < TANK_H; y++) {
        render_tile(y, 1); render_shop(&t, tile_frame + 1, TANK_W);
        assert(!memcmp(tile_frame + 1, full_frame + y * TANK_W, TANK_W * 2));
    }
    render_tile(0, 0);
    g_inventory_item = -1;
    render_shop_leave();
    puts("Shop: first purchase, Buy/Place, removed-control dead zones, movement-screen removal to storage, confirmed sale, Back disarms sale, mussel payout, duplicable sword plant and tiled UI parity.");
}

static void check_font_coverage(void) {
    static const int sizes[][2] = {{5, 7}, {7, 9}, {8, 10}, {11, 14}, {14, 18}, {23, 31}};
    render_tile(0, 0); render_region(0, 0);
    for (unsigned size = 0; size < sizeof sizes / sizeof *sizes; size++) {
        int w = sizes[size][0], h = sizes[size][1];
        for (const char *ch = FONT_CHARS; *ch; ch++) {
            const uint8_t *g = glyph(*ch);
            memset(full_frame, 0x42, sizeof full_frame);
            ctx_t c = ctx_full(full_frame, TANK_W, 1);
            src_t ink = src_color(0xd9eadf, 1);
            draw_font_glyph(&c, 20, 30, w, h, &ink, g);
            int total = 0, dots = 0;
            for (int row = 0; row < 7; row++) for (int bit = 0; bit < 5; bit++)
                dots += (g[row] >> bit) & 1;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                int coverage = 0;
                /* Independent integral reference: 35 equal-area subcells per output pixel. */
                for (int sy = 0; sy < 7; sy++) for (int sx = 0; sx < 5; sx++)
                    coverage += (g[(y * 7 + sy) / h] >> (4 - (x * 5 + sx) / w)) & 1;
                total += coverage;
                uint16_t expected = 0x4242;
                if (coverage == 35) expected = ink.v;
                else if (coverage) blend565(&expected, &ink, (coverage * 255 + 17) / 35);
                assert(full_frame[(y + 30) * TANK_W + x + 20] == expected);
            }
            assert(total == dots * w * h);
            for (int y = 30; y < 30 + h; y++) {
                memset(tile_frame, 0x42, sizeof tile_frame);
                render_tile(y, 1);
                ctx_t tile = ctx_full(tile_frame + 1, TANK_W, 1);
                tile_frame[0] = tile_frame[TANK_W + 1] = 0xc59a;
                draw_font_glyph(&tile, 20, 30, w, h, &ink, g);
                assert(tile_frame[0] == 0xc59a && tile_frame[TANK_W + 1] == 0xc59a);
                assert(!memcmp(tile_frame + 1, full_frame + y * TANK_W, TANK_W * 2));
            }
            render_tile(0, 0);
        }
    }
    assert(glyph('a') == glyph('A'));
    assert(!glyph(' ') && !glyph(0));
    assert(sizeof FONT5X7 / sizeof *FONT5X7 == strlen(FONT_CHARS));
    assert(render_text_w("MINIMUM", 0) == render_text_w("MINIMUM", 1));
    assert(update_text_w("MINIMUM", 0) == render_text_w("MINIMUM", 1));
    for (int scale = 1; scale <= 6; scale++) {
        const char *text = "MWI 08:34 (100%)";
        render_tile(0, 0); render_region(0, 0);
        memset(full_frame, 0x42, sizeof full_frame);
        render_text(full_frame, TANK_W, 20, 40, scale, 0xffffff, text);
        for (int row = 0; row < TANK_H; row++) {
            memset(tile_frame, 0x42, sizeof tile_frame);
            render_tile(row, 1); render_region(19, 41);
            render_text(tile_frame + 1, TANK_W, 20, 40, scale, 0xffffff, text);
            for (int x = 0; x < TANK_W; x++)
                assert(tile_frame[1 + x] == (x >= 19 && x < 60 ? full_frame[row * TANK_W + x] : 0x4242));
        }
        render_tile(0, 0); render_region(0, 0);
        assert(update_text_w(text, scale) == render_text_w(text, scale));
        memset(repeated, 0x42, sizeof repeated);
        update_text(repeated, TANK_W, 20, 40, scale, 0xffffff, text);
        assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * 2));
        for (const char *ch = FONT_CHARS; *ch; ch++) {
            char sample[] = {*ch, 0};
            memset(full_frame, 0x42, sizeof full_frame);
            memset(repeated, 0x42, sizeof repeated);
            render_text(full_frame, TANK_W, 20, 40, scale, 0xffffff, sample);
            update_text(repeated, TANK_W, 20, 40, scale, 0xffffff, sample);
            assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * 2));
        }
    }
    render_tile(0, 0); render_region(0, 0);
}

static void check_font_clock_cache(void) {
    tank_t tank = {0};
    static const int themes[] = {CLOCK_COMPACT, CLOCK_NEON, CLOCK_FLIP};
    render_work_caches(true);
    for (unsigned theme = 0; theme < sizeof themes / sizeof *themes; theme++)
        for (int sample = 0; sample < 25; sample++) {
            tank.aquariums.clock_theme = (uint8_t)themes[theme];
            tank.aquariums.clock_layout = clock_layout_set_size(0, CLOCK_JUMBO);
            int64_t now = sample ? INT64_C(1735689600) + (sample - 1) * 3661 : 0;
            memset(full_frame, 0, sizeof full_frame);
            render_clock_overlay(&tank, full_frame, TANK_W, now);
            /* Normal Jumbo Flip's card borders already exceed this budget;
             * retain its live fallback, but never introduce new fallbacks. */
            bool live_flip = TANK_W == 320 && themes[theme] == CLOCK_FLIP;
            if (g_record_overflow && !live_flip)
                fprintf(stderr, "Font clock cache overflow: %dx%d theme %d sample %d\n",
                        TANK_W, TANK_H, themes[theme], sample);
            assert(!g_record_overflow || live_flip);
        }
    render_work_caches(false);
}

static uint16_t replay_background(int index) {
    return (uint16_t)((unsigned)index * 251u + 0x39e7u);
}
static void check_clock_replay_pixels(void) {
    for (unsigned tone = 0; tone < 256; tone++) {
        src_t source = src_color(tone << 16 | ((tone * 73) & 255) << 8 | ((tone * 151) & 255), 1);
        for (unsigned old = 0; old < 65536; old++) {
            uint16_t expected = (uint16_t)old, actual = expected;
            blend565(&expected, &source, 255);
            blend255_span(&actual, 1, &source);
            assert(actual == expected);
        }
    }
    tank_t tank = {0};
    for (int theme = CLOCK_OFF + 1; theme < CLOCK_THEME_COUNT; theme++)
        for (int size = 0; size < CLOCK_SIZE_COUNT; size++)
            for (int flags = 0; flags < 2; flags++) {
                tank.aquariums.clock_theme = (uint8_t)theme;
                tank.aquariums.clock_layout = clock_layout_set_size(0, size);
                tank.aquariums.clock_flags = flags ? CLOCK_HIDE_PANEL | CLOCK_12H : 0;
                int64_t now = INT64_C(1792803600) + theme * 3661;
                for (int i = 0; i < TANK_W * TANK_H; i++)
                    full_frame[i] = repeated[i] = replay_background(i);
                render_work_caches(false);
                clock_overlay_live(&tank, full_frame, TANK_W, now);
                render_work_caches(true);
                render_clock_overlay(&tank, repeated, TANK_W, now);
                bool known_live_flip = TANK_W == 320 && theme == CLOCK_FLIP && size == CLOCK_JUMBO;
                if (g_record_overflow && !known_live_flip)
                    fprintf(stderr, "Unexpected clock cache fallback %dx%d theme %d size %d flags %d\n", TANK_W, TANK_H, theme, size, flags);
                assert(!g_record_overflow || known_live_flip);
                assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * 2));
                if (!g_record_overflow) for (size_t i = 0; i < g_clock_run_count; i++) {
                    const paint_run_t *run = clock_run(i);
                    for (unsigned band = 0; band < CLOCK_INDEX_BANDS; band++) {
                        bool intersects = run->y < (int)(band + 1) * CLOCK_INDEX_ROWS &&
                            run->y + (run->alpha >> 9) >= (int)band * CLOCK_INDEX_ROWS;
                        bool indexed = (g_clock_runs[i / CLOCK_RUN_PAGE]->bands[band][i % CLOCK_RUN_PAGE / 32] >>
                                        (i % 32)) & 1;
                        assert(indexed == intersects);
                    }
                }
                for (int i = 0; i < TANK_W * TANK_H; i++) repeated[i] = replay_background(i);
                render_region(7, TANK_W - 19);
                for (int y = 0; y < TANK_H; y += 37) {
                    render_tile(y, TANK_H - y < 37 ? TANK_H - y : 37);
                    render_clock_overlay(&tank, repeated + y * TANK_W, TANK_W, now);
                }
                render_tile(0, 0); render_region(0, 0);
                for (int y = 0; y < TANK_H; y++) for (int x = 0; x < TANK_W; x++) {
                    int i = y * TANK_W + x;
                    assert(repeated[i] == (x >= 7 && x < TANK_W - 12 ? full_frame[i] : replay_background(i)));
                }
            }
    render_work_caches(false);
    puts("PASS: cached clock spans match live pixels on nonuniform RGB565 backgrounds, all faces/sizes, transparent panels and clipped tiles/regions");
}

static void check_ornament_spans(void) {
    render_work_caches(false);
    int arch_pixels = 0, ivy_columns = 0;
    for (int y = 0; y < 72; y++) for (int x = 0; x < 136; x++) {
        int dx = x - 68, adx = abs(dx);
        int top = adx <= 50 ? 10 + dx * dx / 700 : 14 + (adx - 50) * 2;
        float ex = dx / 38.0f, ey = (y - 71) / 42.0f;
        if (y < top || ex * ex + ey * ey >= 1) continue;
        static const int strands[] = {-21, -9, 4, 16, 27}, lengths[] = {9, 15, 7, 12, 8};
        float crown = 71 - 42 * sqrtf(fmaxf(0, 1 - ex * ex));
        uint32_t expected = 0;
        bool candidate = false;
        for (int i = 0; i < 5; i++) {
            candidate |= dx == strands[i] || dx == strands[i] + 1;
            if (!expected && abs(dx - strands[i] - (int)(y - crown) / 5 % 2) <= 0 && y - crown < lengths[i])
                expected = (y + i) % 3 ? 0x5e8a5a : 0x8fbd78;
        }
        assert(grand_pixel(49, x, y) == expected);
        arch_pixels++; ivy_columns += candidate;
    }
    assert(arch_pixels > 2000 && ivy_columns * 5 < arch_pixels);
    for (int cache = 0; cache < 2; cache++) for (int item = 9; item < SD_DECOR_FIRST + DECOR_NEW_COUNT; item++) {
        if (!tank_decor_placeable(item)) continue;
        assert(!ornament_pixel(item, -1, 0) && !ornament_pixel(item, 0, -1));
        assert(!ornament_pixel(item, tank_ornament_w(item), 0));
        assert(!ornament_pixel(item, 0, tank_ornament_h(item)));
        render_work_caches(false);
        if (cache) {
            int w = tank_ornament_w(item), h = tank_ornament_h(item);
            if (w > 64 || h > 110 || w * h > 4096) continue;
            render_work_caches(true);
            g_ornament_selected = item;
            assert(ornament_art(item));
        }
        for (int mode = 0; mode < 16; mode++) {
            bool final = (mode & 1) != 0, lit = (mode & 2) != 0;
            bool mirror = (mode & 8) != 0;
            int scale = mode & 4 ? 2 : 1, y0 = TANK_H / 2 - 5, x0 = -3;
            for (int i = 0; i < TANK_W * TANK_H; i++)
                full_frame[i] = repeated[i] = replay_background(i);
            render_tile(TANK_H / 2, 17); render_region(7, 93);
            ctx_t expected = ctx_full(full_frame, TANK_W, mode & 4 ? .45f : 1);
            ctx_t actual = ctx_full(repeated, TANK_W, expected.dim);
            for (int y = 0; y < tank_ornament_h(item); y++)
                for (int x = 0; x < tank_ornament_w(item); x++) {
                    uint32_t rgb = ornament_pixel(item, mirror ? tank_ornament_w(item) - 1 - x : x, y);
                    if (!rgb) continue;
                    src_t source = src_color(shop_art_color(rgb, lit, 0x173942), expected.dim);
                    for (int row = 0; row < scale; row++) {
                        int left = x0 + x * scale, top = y0 + y * scale + row;
                        if (final) span_final(&expected, left, left + scale - 1, top, &source, 255);
                        else span(&expected, left, left + scale - 1, top, &source, 255);
                    }
                }
            ornament_pixel_evaluations = 0;
            draw_ornament_flip(&actual, item, x0, y0, scale, final, lit, 0x173942, mirror);
            int end_column = (actual.ox + actual.w - x0 + scale - 1) / scale;
            if (end_column > tank_ornament_w(item)) end_column = tank_ornament_w(item);
            int end_row = (actual.oy + actual.h - y0 + scale - 1) / scale;
            if (end_row > tank_ornament_h(item)) end_row = tank_ornament_h(item);
            size_t visible_cells = (size_t)(end_column - (actual.ox - x0) / scale) *
                (end_row - (actual.oy - y0) / scale);
            assert(cache ? ornament_pixel_evaluations == 0 : ornament_pixel_evaluations <= visible_cells * 2);
            assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * 2));
            render_tile(0, 0); render_region(0, 0);
        }
    }
    render_work_caches(false);
    puts("PASS: mirrored cached/live ornament spans preserve exact pixels, checked edges and bounded clipped work; bridge skips over 80% of arch square roots");
}

/* companion_ui.c's bevelled key: face, lit lip, shadowed foot */
static void companion_key_face(uint16_t *fb, int x, int y, int w) {
    render_button(fb, TANK_W, x, y, w, 30, 0x183a43, 0x739c99, "", 1);
}

static void check_casino(void) {
    /* exact return-to-player over every reel stop and every race roll */
    long total = 0, stops = 0;
    for (uint32_t a = 0; a < 18; a++) for (uint32_t b = 0; b < 18; b++) for (uint32_t c = 0; c < 18; c++) {
        uint8_t r[3] = {(uint8_t)casino_reel_symbol(a), (uint8_t)casino_reel_symbol(b), (uint8_t)casino_reel_symbol(c)};
        total += casino_reel_pay(r); stops++;
    }
    double reels = (double)total / (double)stops;
    assert(reels > 0.90 && reels < 0.97);
    int wins[4] = {0};
    for (uint32_t r = 0; r < 10000; r++) wins[casino_race_winner(r)]++;
    for (int i = 0; i < 4; i++) {
        double rtp = wins[i] * casino_odds[i] / 10000.0;
        assert(rtp > 0.88 && rtp < 0.91);
    }
    tank_t t;
    bool normal = TANK_W == 320;
    tank_init(&t, 31);
    page_art_boot(&t);
    tank_resolution(normal);
    tank_init(&t, 31);
    tank_new_population(&t);
    t.sd_balance = 100;
    render_casino_open();
    assert(render_casino_active());
    render_games(&t, full_frame, TANK_W);
    assert(!render_games_tap(&t, render_frame_x(320), render_frame_y(140)));   /* REEF REELS */
    render_games(&t, full_frame, TANK_W);
    int before = (int)t.sd_balance;
    assert(!render_games_tap(&t, render_frame_x(350), render_frame_y(285)));   /* SPIN at 10 */
    int delta = (int)t.sd_balance - before;
    assert(delta >= -10 && delta % 10 == 0);   /* stake lost, returned, or a fixed multiple won */
    for (int i = 0; i < 30; i++) render_games_tick(0.1f);
    render_games(&t, full_frame, TANK_W);
    assert(!render_games_tap(&t, render_frame_x(390), render_frame_y(24)));    /* back to the lobby */
    assert(!render_games_tap(&t, render_frame_x(100), render_frame_y(140)));   /* FISH RACES */
    before = (int)t.sd_balance;
    assert(!render_games_tap(&t, render_frame_x(100), render_frame_y(110)));   /* back lane 0 */
    assert(!render_games_tap(&t, render_frame_x(350), render_frame_y(285)));   /* RACE */
    delta = (int)t.sd_balance - before;
    assert(delta == -10 || delta == 10);
    for (int i = 0; i < 60; i++) render_games_tick(0.1f);
    render_games(&t, full_frame, TANK_W);
    t.sd_balance = 3;
    assert(!render_games_tap(&t, render_frame_x(350), render_frame_y(285)));
    assert(t.sd_balance == 3);                                                    /* not enough: no bet */
    assert(!render_games_tap(&t, render_frame_x(390), render_frame_y(24)));
    assert(render_games_tap(&t, render_frame_x(390), render_frame_y(24)));      /* lobby BACK closes */
    assert(!render_casino_active());
    render_casino_open(); render_games_open();
    assert(!render_casino_active());
    extern int casino_hilo_pay(int, int, int, int);
    extern int casino_shell_pay(int, int, uint32_t);
    extern bool casino_dive_survive(int, uint32_t);
    extern int casino_wheel_pay(int, int, uint32_t);
    extern int casino_test_return(void);
    double returns[4] = {0}, dive_depths[5] = {0};
    uint32_t rng = 0x1234abcdu;
    for (int n = 0; n < 100000; n++) {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        int pearl = 2 + n % 11;
        returns[0] += casino_hilo_pay(50, pearl, n % 2, 1 + (int)(rng % 13u));
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        returns[1] += casino_shell_pay(50, n % 3, rng);
        returns[3] += casino_wheel_pay(50, n % 3, rng);
        bool alive = true;
        for (int depth = 0; depth < 5; depth++) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            if (!casino_dive_survive(depth, rng)) alive = false;
            /* Test every cash-out depth, not just a single strategy. */
            static const int pay[5] = {14, 16, 20, 26, 34};
            if (alive) dive_depths[depth] += 50 * pay[depth] / 10;
            if (alive && depth == n % 5) returns[2] += 50 * pay[depth] / 10;
        }
    }
    for (int i = 0; i < 4; i++) {
        returns[i] /= 5000000.0;
        assert(returns[i] > 0.85 && returns[i] < 0.995);
    }
    for (int depth = 0; depth < 5; depth++) {
        double rtp = dive_depths[depth] / 5000000.0;
        assert(rtp > 0.92 && rtp < 0.95);
        printf("Dive depth %d RTP %.2f%%\n", depth + 1, rtp * 100);
    }
    /* Exact Hi-Lo edge at every visible value, direction and stake. */
    for (int pearl = 2; pearl <= 12; pearl++) for (int pick = 0; pick < 2; pick++)
        for (int k = 0; k < 4; k++) {
            int pay = 0;
            for (int next = 1; next <= 13; next++) pay += casino_hilo_pay(casino_bets[k], pearl, pick, next);
            assert(pay < 13 * casino_bets[k]);
        }
    /* Each new page: refusal, stake selection, one settlement and no replay
     * on result ticks or BACK. Tests use revealed outcomes, not wallet deltas. */
    extern bool casino_test_practice(void);
    extern bool casino_test_played(void);
    render_casino_open();
    for (int game = 0; game < 4; game++) {
        t.sd_balance = 1000;
        assert(!render_games_tap(&t, render_frame_x(game % 2 ? 320 : 100), render_frame_y(game < 2 ? 190 : 266)));
        render_games(&t, full_frame, TANK_W);
        profile_state_t saved = t.profile;
        t.profile = (profile_state_t){.marker = 0x50524631u, .version = 1, .mode = GAME_MODE_CREATIVE, .chosen = 1, .reserved = 2};
        t.creative = (creative_state_t){0x43525631u, 1, 1, 0};
        before = (int)t.sd_balance;
        assert(!render_games_tap(&t, render_frame_x(350), render_frame_y(285)));
        /* Creative plays the round for free: the reveal happens, the wallet does not move. */
        assert(casino_test_played());
        if (game == 2) assert(!render_games_tap(&t, render_frame_x(330), render_frame_y(234)));  /* SURFACE settles */
        assert(casino_test_practice());
        assert(t.sd_balance == before);
        for (int i = 0; i < 30; i++) render_games_tick(0.1f);
        render_games(&t, full_frame, TANK_W);
        assert(t.sd_balance == before);
        assert(!render_games_tap(&t, render_frame_x(390), render_frame_y(24)));
        assert(t.sd_balance == before);
        t.profile = saved; memset(&t.creative, 0, sizeof t.creative);
        assert(!render_games_tap(&t, render_frame_x(game % 2 ? 320 : 100), render_frame_y(game < 2 ? 190 : 266)));
        t.sd_balance = 3;
        assert(!render_games_tap(&t, render_frame_x(350), render_frame_y(285)));
        assert(t.sd_balance == 3);
        t.sd_balance = 1000;
        assert(!render_games_tap(&t, render_frame_x(240), render_frame_y(285))); /* 50 */
        before = (int)t.sd_balance;
        assert(!render_games_tap(&t, render_frame_x(350), render_frame_y(285)));
        if (game == 2) {
            /* If the first step survives, wallet is unchanged until SURFACE. */
            assert(t.sd_balance == before || t.sd_balance == before - 50);
            assert(!render_games_tap(&t, render_frame_x(330), render_frame_y(234)));
        }
        int payout = casino_test_return();
        assert(t.sd_balance == before - 50 + payout);
        for (int i = 0; i < 30; i++) render_games_tick(0.1f);
        render_games(&t, full_frame, TANK_W);
        assert(t.sd_balance == before - 50 + payout);
        assert(!render_games_tap(&t, render_frame_x(390), render_frame_y(24)));
        assert(t.sd_balance == before - 50 + payout);
    }
    /* A live Dive also settles exactly once when BACK surfaces it. */
    for (int n = 0; n < 20; n++) {
        t.sd_balance = 1000;
        assert(!render_games_tap(&t, render_frame_x(100), render_frame_y(266)));
        before = (int)t.sd_balance;
        assert(!render_games_tap(&t, render_frame_x(350), render_frame_y(285)));
        bool live = t.sd_balance == before;
        assert(!render_games_tap(&t, render_frame_x(390), render_frame_y(24)));
        assert(t.sd_balance == before + (live ? 20 : -50));
        if (live) break;
        assert(n < 19);
    }
    render_games_open();
    printf("PASS: casino reels %.2f%%, races ~89.5%%; Hi-Lo %.2f%%, shells %.2f%%, dive %.2f%%, wheel %.2f%% RTP; once-only settlements and refusals\n",
        reels * 100, returns[0] * 100, returns[1] * 100, returns[2] * 100, returns[3] * 100);
}

static void check_companion_navigation(void) {
    tank_t tank;
    tank_init(&tank, 77);
    tank_new_population(&tank);
    tank_t before = tank;
    render_life_open();
    /* FISH opens the Fish hub; SUMMARY opens the companion and its BACK returns to the hub */
    assert(render_life_tap(&tank, render_frame_x(100), render_frame_y(100)) == HOME_NONE);
    assert(g_home_category == 1 && !g_life_page);
    assert(render_life_tap(&tank, render_frame_x(100), render_frame_y(100)) == HOME_NONE);
    assert(g_home_category == 1 && g_life_page && companion_current_section() == COMPANION_SECTION_SUMMARY);
    assert(render_life_tap(&tank, render_frame_x(390), render_frame_y(24)) == HOME_NONE);
    assert(!g_life_page && g_home_category == 1);
    assert(render_life_tap(&tank, render_frame_x(370), render_frame_y(332)) == HOME_BANK);
    assert(!g_life_page && g_home_category == 1);
    assert(render_life_tap(&tank, render_frame_x(390), render_frame_y(24)) == HOME_NONE);
    assert(!g_life_page && g_home_category == 0);
    assert(render_life_tap(&tank, render_frame_x(400), render_frame_y(334)) == HOME_SETTINGS);
    render_life_open();
    assert(render_life_tap(&tank, render_frame_x(330), render_frame_y(180)) == HOME_GAMES);
    assert(render_life_tap(&tank, render_frame_x(100), render_frame_y(260)) == HOME_CASINO);
    assert(render_life_tap(&tank, render_frame_x(330), render_frame_y(260)) == HOME_NONE);
    assert(g_life_page && companion_current_section() == COMPANION_SECTION_HELP);
    assert(render_life_tap(&tank, render_frame_x(390), render_frame_y(24)) == HOME_NONE);
    assert(!g_life_page && g_home_category == 0);
    render_life_story_open(true, 0);
    assert(render_life_take_story() && !render_life_take_story());
    assert(g_life_page && companion_current_section() == COMPANION_SECTION_RPG);
    assert(render_life_tap(&tank, render_frame_x(390), render_frame_y(24)) == HOME_GAMES);
    render_life_open();
    /* Main > MARKET opens the Market hub, not the Fish Market directly. */
    assert(render_life_tap(&tank, render_frame_x(100), render_frame_y(180)) == HOME_NONE);
    assert(!g_life_page && g_home_category == 3);
    assert(render_life_tap(&tank, render_frame_x(100), render_frame_y(100)) == HOME_NONE);
    assert(g_life_page && companion_current_section() == COMPANION_SECTION_MARKET);
    assert(render_life_tap(&tank, render_frame_x(390), render_frame_y(24)) == HOME_NONE);
    assert(!g_life_page && g_home_category == 3);
    assert(!memcmp(&before, &tank, sizeof tank));
    for (int section = COMPANION_SECTION_CARE; section <= COMPANION_SECTION_SYMBOLS; section++) {
        if (section == 17) continue;
        companion_open_section(section);
        companion_render(&tank, full_frame, TANK_W);
        memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * 2);
        companion_key_face(repeated, 346, 8, 90);
        render_text(repeated, TANK_W, 354, 15, 2, 0xe7f4dc, "BACK");
        assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * 2));
    }
    companion_open_section(COMPANION_SECTION_WARDROBE);
    companion_tap(&tank, render_frame_x(60), render_frame_y(180));
    companion_render(&tank, full_frame, TANK_W);
    memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * 2);
    companion_tap(&tank, render_frame_x(370), render_frame_y(100));
    companion_render(&tank, repeated, TANK_W);
    assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * 2));
    companion_open_section(COMPANION_SECTION_CREATURE_COLORS);
    assert(companion_current_section() == COMPANION_SECTION_SUMMARY);
    assert(!render_lock_hit(render_frame_x(RENDER_LOCK_X + 2), render_frame_y(RENDER_TOOLS_Y + 2)));
    assert(render_creature_colors_hit(&tank, RENDER_CARD_SHRIMP, 160, 200) == -1);
    render_shop_leave();
    assert(shp_rows(&tank) == progression_shop_count(&tank));
}

static void check_ground_cover_mask(unsigned planted) {
    tank_t t = help_tank;
    size_t bytes = (size_t)TANK_W * TANK_H * sizeof *full_frame;
    t.foliage = (foliage_state_t){1, (1u << FOLIAGE_COUNT) - 1, planted, 0};
    memset(full_frame, 0, bytes);
    ctx_t c = ctx_full(full_frame, TANK_W, 1);
    draw_ground_cover(&c, &t, false);
    int colored = 0;
    for (int y = 0; y < TANK_H; y++) for (int x = 0; x < TANK_W; x++) {
        if (!full_frame[y * TANK_W + x]) continue;
        assert(y >= TANK_SAND_TOP - 12 && y <= TANK_SAND_TOP + 19);
        colored++;
    }
    if (planted & ((1u << FOLIAGE_KELP) - 1)) assert(colored > TANK_W * 2 && colored < TANK_W * 22);
    else assert(!colored);
    memset(repeated, 0, bytes);
    for (int y = 0; y < TANK_H; y++) {
        render_tile(y, 1);
        ctx_t row = ctx_full(repeated + y * TANK_W, TANK_W, 1);
        draw_ground_cover(&row, &t, false);
    }
    render_tile(0, 0);
    assert(!memcmp(full_frame, repeated, bytes));
    memset(repeated, 0, bytes);
    for (int x = 0; x < TANK_W; x++) {
        render_region(x, 1);
        ctx_t column = ctx_full(repeated, TANK_W, 1);
        draw_ground_cover(&column, &t, false);
    }
    render_region(0, 0);
    assert(!memcmp(full_frame, repeated, bytes));
}

static void check_ground_cover(void) {
    menu_width = TANK_W;
    tank_t t = help_tank;
    t.foliage = (foliage_state_t){1, (1u << FOLIAGE_COUNT) - 1, (1u << FOLIAGE_COUNT) - 1, 0};
    uint32_t hashes[FOLIAGE_COUNT];
    for (int kind = 0; kind < FOLIAGE_KELP; kind++) {
        unsigned tones = 0;
        uint32_t hash = 2166136261u;
        for (int y = 0; y < GROUND_COVER_H; y++) for (int x = 0; x < GROUND_COVER_W; x++) {
            unsigned index = GROUND_COVER_ART[kind][y][x];
            assert(index < 16);
            if (index) tones |= 1u << index;
            hash = (hash ^ index) * 16777619u;
        }
        int colors = 0;
        for (; tones; tones >>= 1) colors += tones & 1;
        assert(colors >= 8);
        for (int prior = 0; prior < kind; prior++) assert(hashes[prior] != hash);
        hashes[kind] = hash;
    }
    for (unsigned planted = 0; planted < (1u << FOLIAGE_COUNT); planted++)
        check_ground_cover_mask(planted);
    for (int kind = 0; kind < FOLIAGE_COUNT; kind++) {
        int item = SD_FOLIAGE_FIRST + kind, row = -1;
        for (int r = 0; r < progression_shop_count(&t); r++)
            if (progression_shop_item(&t, r) == item) row = r;
        assert(row >= 0);
        render_shop_leave(); g_shp_page = row / SHP_PER_PAGE;
        assert(inventory_touch(&t, 120, SHP_ROW_Y0 + row % SHP_PER_PAGE * SHP_ROW_DY + 10) == SHOP_TAP_KEPT);
        assert(g_shp_modal == item && g_inventory_item < 0);
        assert(inventory_touch(&t, 224, SHP_MODAL_Y + SHP_MODAL_H - 28) == SHOP_TAP_BUY + item);
        assert(SHOP_TAP_BUY + item < SHOP_TAP_MOVE);
        render_shop_leave(); g_shp_modal = item;
        char name[32]; snprintf(name, sizeof name, "ground-cover-%d", kind);
        menu_begin(name); render_shop(&t, full_frame, TANK_W); menu_end(NULL);
    }
    render_shop_leave();
    const char *const *income = progression_sd_earn_lines();
    for (int line = 0; income[line]; line++) {
        assert(text_w(income[line], 2) <= SHP_MODAL_W - 16);
        assert(!strstr(income[line], "FULLY TRUSTS") && !strstr(income[line], "GROWS UP"));
    }
    g_shp_earn = true;
    menu_begin("shop-income"); render_shop(&t, full_frame, TANK_W); menu_end(NULL);
    render_shop_leave();
    puts("PASS: all ground-cover mixtures stay low with exact clipped rows/columns; catalog actions do not alias movement");
}

static void check_kelp_forest(void) {
    for (int cell = 0; cell < TANK_W / 32; cell++) {
        int top = TANK_BOT - 14 - (75 + cell % 4 * 21);
        int tip_pixels = 0, leaf_pixels = 0;
        for (int local = 0; local < 32; local++) {
            assert(!kelp_forest_material(cell * 32 + local, top - 1));
            tip_pixels += kelp_forest_material(cell * 32 + local, top) != 0;
        }
        assert(tip_pixels == 1);
        for (int down = 4; down <= 20; down++) {
            int y = top + down;
            int bend = (int)(sinf(y * .08f) * 3);
            int center = cell * 32 + 15 + bend + (cell % 2 ? 6 : -6);
            int dy = down - 12;
            for (int dx = -7; dx <= 7; dx++) {
                if (dx * dx * 2 + dy * dy >= 80) continue;
                uint32_t material = kelp_forest_material(center + dx, y);
                assert(material == 0x82ad80 || material == 0x315e51 ||
                       material == 0xb3c293 || material == 0x4c7e60);
                leaf_pixels++;
            }
        }
        assert(leaf_pixels > 150);
    }
    puts("PASS: Kelp Forest tips taper and the entire first leaf survives every stalk height without horizontal cuts");
}

static int source_ornament_grips(int item, uint8_t *gx, uint8_t *gy, uint8_t *ghw) {
    int w = tank_ornament_w(item), h = tank_ornament_h(item), n = 0;
    int16_t top[256];
    assert(w <= 256);
    for (int x = 0; x < w; x++) {
        top[x] = -1;
        for (int y = 0; y < h; y++) if (ornament_pixel(item, x, y)) { top[x] = (int16_t)y; break; }
    }
    int cx[3], cy[3], nc = 0;
    for (int band = 0; band < 3; band++) {
        int b0 = w * band / 3, b1 = w * (band + 1) / 3, mid = (b0 + b1) / 2, bx = -1;
        for (int x = b0; x < b1; x++) {
            if (top[x] < 0 || h - top[x] < 14) continue;
            int solid = 0;
            for (int y = top[x]; y < h && y < top[x] + 8; y++) solid += ornament_pixel(item, x, y) != 0;
            if (solid < 6) continue;
            if (bx < 0 || top[x] < top[bx] || (top[x] == top[bx] && abs(x - mid) < abs(bx - mid))) bx = x;
        }
        if (bx >= 0) { cx[nc] = bx; cy[nc] = top[bx]; nc++; }
    }
    while (n < GRIPS_MAX) {
        int best = -1;
        for (int i = 0; i < nc; i++) {
            bool apart = true;
            for (int j = 0; j < n; j++) if (abs(cx[i] - gx[j]) < 10) apart = false;
            if (apart && (best < 0 || cy[i] < cy[best])) best = i;
        }
        if (best < 0) break;
        int y = cy[best] + 3 < h ? cy[best] + 3 : h - 1, l = cx[best], r = cx[best];
        while (l > 0 && ornament_pixel(item, l - 1, y)) l--;
        while (r < w - 1 && ornament_pixel(item, r + 1, y)) r++;
        int half = (r - l + 1) / 2;
        gx[n] = (uint8_t)cx[best]; gy[n] = (uint8_t)y;
        ghw[n++] = (uint8_t)(half < 2 ? 2 : half > 10 ? 10 : half);
    }
    return n;
}

/* every standing piece alone with the seahorse: it finds grips on the piece's own art
 * (the large pieces several), holds one at the art's top, and names the piece */
static void check_decor_perches(void) {
    int sway = g_buoy_sway, bob = g_buoy_bob;
    g_buoy_sway = g_buoy_bob = 0;
    for (int item = 9; item < SD_ITEM_COUNT; item++) {
        if (item == 13 || tank_decor_surface(item) || !tank_decor_movable(item)) continue;
        uint8_t x[3] = {0}, y[3] = {0}, hw[3] = {0}, ax[3] = {0}, ay[3] = {0}, ahw[3] = {0};
        int n = source_ornament_grips(item, x, y, hw);
        assert(n == ornament_grips(item, ax, ay, ahw, 3));
        assert(!memcmp(x, ax, 3) && !memcmp(y, ay, 3) && !memcmp(hw, ahw, 3));
    }
    g_buoy_sway = sway; g_buoy_bob = bob;
    int pieces = 0, held = 0;
    for (int item = 9; item < SD_ITEM_COUNT; item++) {
        if (item == 13 || tank_decor_surface(item) || !tank_decor_movable(item)) continue;
        tank_t t;
        tank_init(&t, 178); tank_new_population(&t);
        t.sd_unlocks = SD_ITEM_SEAHORSE;
        t.foliage = (foliage_state_t){0};
        t.polish.scenery_unlocks = 0;
        if (SD_IS_NEW_DECOR(item)) t.content.owned = 1u << (item - SD_DECOR_FIRST);
        else if (SD_IS_SCENERY(item)) t.polish.scenery_unlocks = (uint8_t)(1u << (item - SD_SCENERY_FIRST));
        else if (item < 32) t.sd_unlocks |= 1u << item;
        if (!tank_decor_owned(&t, item)) continue;
        tank_decor_set(&t, item, TANK_W * .5f, DECOR_Z_BACK);
        render_tank(&t, full_frame, TANK_W);
        tank_seahorse_place(&t);
        pieces++;
        if (t.sh_akind != SH_ANCHOR_POST) continue;
        assert(t.sh_aitem == item);
        int w = tank_ornament_w(item), h = tank_ornament_h(item);
        float left = (int)tank_decor_x(&t, item) - w / 2;
        assert(t.sh_ax >= left && t.sh_ax <= left + w);
        assert(t.sh_ay >= TANK_BOT - 60 - h && t.sh_ay < TANK_BOT);
        held++;
        if (tank_decor_grand(item)) {
            /* the big pieces: several grips, and the mirror carries them across */
            uint8_t gx[3], gy[3], ghw[3];
            int grips = ornament_grips(item, gx, gy, ghw, 3);
            if (grips < 2) fprintf(stderr, "decor %d: %d grips\n", item, grips);
            assert(grips >= 2);
            tank_decor_set_mirrored(&t, item, true);
            tank_seahorse_place(&t);
            assert(t.sh_akind == SH_ANCHOR_POST && t.sh_aitem == item);
        }
    }
    assert(pieces > 40 && held * 10 >= pieces * 9);
    tank_t crowded = {0};
    tank_init(&crowded, 178); tank_new_population(&crowded);
    crowded.sd_unlocks = UINT32_MAX;
    crowded.polish.scenery_unlocks = 0x3f;
    crowded.content.owned = (1u << DECOR_NEW_COUNT) - 1;
    crowded.foliage = (foliage_state_t){0};
    crowded.sd_unlocks &= ~SD_ITEM_PLANT;
    render_tank(&crowded, full_frame, TANK_W);
    for (int item = 9; item < SD_ITEM_COUNT; item++) {
        if (item == 13 || tank_decor_surface(item) || !tank_decor_movable(item) || !tank_decor_owned(&crowded, item)) continue;
        uint8_t x[3], y[3], hw[3];
        int n = ornament_grips(item, x, y, hw, 3);
        int w = tank_ornament_w(item), h = tank_ornament_h(item);
        crowded.sh_akind = SH_ANCHOR_POST; crowded.sh_aitem = item;
        crowded.sh_ax = (int)tank_decor_x(&crowded, item) - w / 2 + x[n - 1] + .5f;
        crowded.sh_ay = (tank_fixed_index(item) >= 0 ? TANK_BOT - (SD_IS_SCENERY(item) ? 52 : 48) :
                         TANK_BOT - 14 + DECOR_SINK - h) + y[n - 1];
        crowded.sh_x = crowded.sh_tx = crowded.sh_ax; crowded.sh_y = crowded.sh_ty = crowded.sh_ay;
        crowded.sh_mode = SH_PERCH; crowded.sh_stay = 60;
        tank_tick(&crowded, .01f, advisor_rules);
        assert(crowded.sh_akind == SH_ANCHOR_POST && crowded.sh_aitem == item && crowded.sh_mode == SH_PERCH);
    }
    printf("PASS: the seahorse finds grips on %d of %d standing decorations, several on each large piece\n", held, pieces);
}

static void check_kelp(void) {
    tank_t t;
    tank_init(&t, 177); tank_new_population(&t);
    t.foliage = (foliage_state_t){1, 1u << FOLIAGE_KELP, 1u << FOLIAGE_KELP, 0};
    t.sd_unlocks = SD_ITEM_SEAHORSE;
    tank_seahorse_place(&t);
    assert(t.sh_mode == SH_PERCH && t.sh_akind == SH_ANCHOR_KELP && t.sh_bed == -1);
    float x, y;
    assert(tank_kelp_anchor(&t, t.sh_frond, &x, &y));
    assert(fabsf(t.sh_x - x) < .01f && fabsf(t.sh_y - y) < .01f);
    assert(!strcmp(tank_seahorse_holding(&t), "KELP"));
    tank_t before = t;
    size_t bytes = (size_t)TANK_W * TANK_H * sizeof *full_frame;
    uint32_t first = 0;
    bool changed = false;
    int expected = 0;
    for (int row = 0; row < KELP_HEIGHT; row++)
        for (int col = 0; col < KELP_WIDTH; col++)
            if (KELP_ART[row][col]) expected += KELP_PATCH_COUNT;
    assert(expected > 500 && expected < KELP_WIDTH * KELP_HEIGHT * KELP_PATCH_COUNT);
    for (int phase = 0; phase < 6; phase++) {
        t.clock = phase * .5f;
        memset(full_frame, 0, bytes);
        ctx_t c = ctx_full(full_frame, TANK_W, 1);
        draw_kelp(&c, &t, false, false);
        draw_kelp(&c, &t, false, true);
        uint32_t hash = 2166136261u;
        int colored = 0;
        for (int row = 0; row < TANK_H; row++) for (int col = 0; col < TANK_W; col++) {
            uint16_t pixel = full_frame[row * TANK_W + col];
            hash = (hash ^ pixel) * 16777619u;
            if (!pixel) continue;
            colored++;
            assert(row >= TANK_SAND_TOP + 10 - KELP_HEIGHT && row <= TANK_SAND_TOP + 10);
        }
        assert(colored == expected);
        if (!phase) first = hash;
        else if (hash != first) changed = true;
        memset(repeated, 0, bytes);
        for (int row = 0; row < TANK_H; row++) {
            render_tile(row, 1);
            ctx_t clip = ctx_full(repeated + row * TANK_W, TANK_W, 1);
            draw_kelp(&clip, &t, false, false);
            draw_kelp(&clip, &t, false, true);
        }
        render_tile(0, 0);
        assert(!memcmp(full_frame, repeated, bytes));
        memset(repeated, 0, bytes);
        for (int col = 0; col < TANK_W; col++) {
            render_region(col, 1);
            ctx_t clip = ctx_full(repeated, TANK_W, 1);
            draw_kelp(&clip, &t, false, false);
            draw_kelp(&clip, &t, false, true);
        }
        render_region(0, 0);
        assert(!memcmp(full_frame, repeated, bytes));
        assert(abs(tank_kelp_sway(&t, 0)) <= 1);
    }
    assert(changed);
    static const float clocks[] = {-1, 0, .499f, .5f, .999f, 1, 2.5f, 3, 1e9f, 1e12f};
    static const int sway[] = {0, 1, 1, 0, -1, -1};
    for (size_t i = 0; i < sizeof clocks / sizeof *clocks; i++) {
        t.clock = clocks[i];
        int phase = (int)fmodf(floorf(fmaxf(t.clock, 0) * 2), 6);
        for (int patch = 0; patch < KELP_PATCH_COUNT; patch++)
            assert(tank_kelp_sway(&t, patch) == sway[(phase + patch * 2) % 6]);
    }
    t.clock = before.clock;
    assert(!memcmp(&before, &t, sizeof t));
    t.foliage.planted = 0;
    tank_tick(&t, .04f, advisor_rules);
    assert(t.sh_akind != SH_ANCHOR_KELP && t.sh_mode != SH_PERCH);
    t.sd_unlocks |= SD_ITEM_PLANT;
    tank_plant_place(&t);
    float top;
    tank_veg_bed(&t, 3, NULL, NULL, &top, NULL);
    float sword_height = TANK_BOT - 16 - top;
    assert(KELP_HEIGHT >= sword_height * .4f && KELP_HEIGHT <= sword_height * .6f);
    assert(!tank_kelp_anchor(&t, 0, NULL, NULL));
    puts("PASS: kelp is half-height sword foliage, animates gently, clips exactly and supports/relinquishes real seahorse perches");
}

static void check_retired_lantern(void) {
    tank_t t = help_tank;
    t.aquariums.clock_theme = CLOCK_OFF;
    t.clock_requested = false;
    size_t bytes = (size_t)TANK_W * TANK_H * 2;
    render_damage_policy(RENDER_DAMAGE_PARTIAL);
    for (int night = 0; night < 2; night++) {
        t.night = night != 0;
        t.sd_unlocks &= ~SD_ITEM_PUMPKIN;
        render_set_scene_cache(NULL);
        render_tank(&t, full_frame, TANK_W);
        render_damage_begin(&t, true);
        for (int i = 0; i < 3; i++) render_damage_begin(&t, false);
        uint16_t damage[TANK_MAX_H], blocks[6];
        memcpy(damage, g_damage, sizeof damage);
        memcpy(blocks, g_damage_blocks, sizeof blocks);
        t.sd_unlocks |= SD_ITEM_PUMPKIN; /* Deliberately bypass migrations and progression. */
        render_set_pumpkin_hidden(false);
        render_tank(&t, repeated, TANK_W);
        assert(!memcmp(full_frame, repeated, bytes));
        assert(pc_index(8) == -1 && g_pk_lx == -1);
        render_damage_begin(&t, false);
        assert(!memcmp(damage, g_damage, sizeof damage));
        assert(!memcmp(blocks, g_damage_blocks, sizeof blocks));
        memset(repeated, 0x5a, bytes);
        memcpy(full_frame, repeated, bytes);
        render_decor_thumbnail(repeated, TANK_W, 80, 80, 40, 8, true);
        assert(!memcmp(full_frame, repeated, bytes));
        int glow = -1;
        assert(!render_pumpkin_px(&glow) && !glow && !render_glow_rgb(&t));
    }
    render_damage_policy(RENDER_DAMAGE_ADAPTIVE);
    puts("PASS: raw retired lantern bit adds no day/night pixels, thumbnail, light or damage rectangles");
}

static void benchmark_modern_surfaces(void) {
    tank_t t;
    tank_init(&t, 77); tank_new_population(&t);
    assert(t.n_fish > 0);
    const int samples = 500;
    render_tile(0, 0); render_region(0, 0);
    render_set_card_cache(NULL); render_set_scene_cache(NULL);
    printf("HOST UI %dx%d (500 warmed draws, existing framebuffer only):", TANK_W, TANK_H);
    for (int surface = 0; surface < 12; surface++) {
        render_life_open();
        if (surface >= 2 && surface < 5) {
            companion_open_section(COMPANION_SECTION_SYMBOLS);
            for (int p = 2; p < surface; p++)
                companion_tap(&t, render_frame_x(330), render_frame_y(326));
        }
        if (surface >= 5) {
            t.aquariums.clock_theme = (uint8_t)(surface - 4);
            t.aquariums.clock_layout = clock_layout_set_size(0, CLOCK_MEDIUM);
        }
        clock_t start = 0;
        for (int sample = -1; sample < samples; sample++) {
            if (!sample) start = clock();
            if (!surface) render_life(&t, full_frame, TANK_W);
            else if (surface == 1) render_stats_card(&t, 0, full_frame, TANK_W);
            else if (surface < 5) companion_render(&t, full_frame, TANK_W);
            else render_clock_overlay(&t, full_frame, TANK_W, INT64_C(1735745662));
        }
        double mean_ms = (double)(clock() - start) * 1000 / CLOCKS_PER_SEC / samples;
        printf(" %s%d=%.3fms", surface == 0 ? "Home" : surface == 1 ? "Card" :
               surface < 5 ? "Guide" : "Clock", surface < 2 ? 0 : surface < 5 ? surface - 2 : surface - 4, mean_ms);
    }
    printf(" (optional existing work caches: %zu bytes)\n", render_work_cache_bytes());
}

static void check_content_page_tiles(void) {
    tank_t t; tank_init(&t, 799); tank_new_population(&t);
    t.sd_balance = 100000; t.journal.xp = 20000;
    for (int kind = 0; kind < 3; kind++) {
        int count = kind == 0 ? DECOR_NEW_COUNT + FOLIAGE_COUNT : WEAR_COUNT - 1;
        if (kind) companion_open_section(COMPANION_SECTION_WARDROBE);
        for (int item = 0; item < count; item++) {
            if (!kind) {
                render_shop_leave();
                g_shp_modal = SD_DECOR_FIRST + item;
            } else if (kind == 2) {
                companion_tap(&t, render_frame_x(60), render_frame_y(180));
            }
            render_tile(0, 0); render_region(0, 0);
            memset(full_frame, 0, sizeof full_frame);
            if (!kind) render_shop(&t, full_frame, TANK_W);
            else companion_render(&t, full_frame, TANK_W);
            for (int row = 0; row < TANK_H; row += 40) {
                int height = TANK_H - row < 40 ? TANK_H - row : 40;
                int length = TANK_W * height;
                memset(tile_frame, 0, sizeof tile_frame);
                tile_frame[0] = tile_frame[length + 1] = 0x96a5;
                render_tile(row, height);
                if (!kind) render_shop(&t, tile_frame + 1, TANK_W);
                else companion_render(&t, tile_frame + 1, TANK_W);
                assert(tile_frame[0] == 0x96a5 && tile_frame[length + 1] == 0x96a5);
                assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W,
                               (size_t)length * sizeof *full_frame));
            }
            render_tile(0, 0);
            if (kind == 2) companion_tap(&t, render_frame_x(390), render_frame_y(23));
            if (kind) companion_tap(&t, render_frame_x(400), render_frame_y(235));
        }
    }
    render_shop_leave(); render_tile(0, 0); render_region(0, 0);
    puts("PASS: all new decor/foliage modals and twelve wardrobe/color pages match exact guarded 40-row rendering");
}

static void check_fish_material(void) {
    const float xs[] = {28, 65, 87, 70, 32, 17};
    const float ys[] = {21, 18, 40, 63, 67, 43};
    render_tile(0, 0);
    memset(full_frame, 0, sizeof full_frame);
    memset(repeated, 0, sizeof repeated);
    ctx_t flat = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
    ctx_t shaded = flat; shaded.fb = repeated;
    fill_poly(&flat, xs, ys, 6, 0x659dba);
    fill_fish_material(&shaded, xs, ys, 6, 0x659dba, .3f);
    uint16_t colors[5]; int count = 0;
    for (int i = 0; i < TANK_W * TANK_H; i++) {
        assert((full_frame[i] != 0) == (repeated[i] != 0));
        if (!repeated[i]) continue;
        int k = 0;
        while (k < count && colors[k] != repeated[i]) k++;
        if (k == count) { assert(count < 5); colors[count++] = repeated[i]; }
    }
    assert(count == 5);
    flat.dim = .2f;
    memset(full_frame, 0, sizeof full_frame);
    fill_fish_material(&flat, xs, ys, 6, 0x659dba, .3f);
    for (int i = 0; i < TANK_W * TANK_H; i++) {
        uint16_t dim = full_frame[i], lit = repeated[i];
        assert((dim >> 11) <= (lit >> 11));
        assert(((dim >> 5) & 63) <= ((lit >> 5) & 63));
        assert((dim & 31) <= (lit & 31));
    }
    for (int row = 0; row < TANK_H; row++) {
        memset(tile_frame, 0, sizeof tile_frame);
        ctx_t tile = shaded; tile.fb = tile_frame + 1; tile.oy = row; tile.h = 1;
        tile_frame[0] = tile_frame[TANK_W + 1] = 0xc59a;
        fill_fish_material(&tile, xs, ys, 6, 0x659dba, .3f);
        assert(tile_frame[0] == 0xc59a && tile_frame[TANK_W + 1] == 0xc59a);
        assert(!memcmp(tile_frame + 1, repeated + row * TANK_W, TANK_W * sizeof *repeated));
    }
}

static void capture_typography(const char *directory) {
    render_tile(0, 0); render_region(0, 0);
    ctx_t c = ctx_page(full_frame, TANK_W);
    rect_fill(&c, 0, 0, PAGE_W, PAGE_H, 0x031015);
    draw_text(&c, 18, 14, 3, 0xffffff, "POCKET TANK CYD");
    draw_text(&c, 18, 52, 2, 0x9fd8e2, "NORMAL / ENLARGED");
    draw_text(&c, 18, 80, 1, 0xffffff, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    draw_text(&c, 18, 102, 2, 0xffffff, "ABCDEFGHIJKLM");
    draw_text(&c, 18, 126, 2, 0xffffff, "NOPQRSTUVWXYZ");
    draw_text(&c, 18, 154, 2, 0x9fd8e2, "0123456789 12:34 25C");
    draw_text(&c, 18, 182, 1, 0xa4c5ce, "SAND DOLLARS: 1234 / DAILY CARE");
    draw_text(&c, 18, 204, 2, 0xffffff, "WI-FI / SYNC 100%");
    button(&c, 18, 240, 194, 44, 0x1c2f36, 0x9fd8e2, "SETTINGS", 2);
    button(&c, 232, 240, 194, 44, 0x1c2f36, 0x9fd8e2, "BACK", 2);
    draw_text(&c, 18, 304, 3, 0xffffff, "BOLT PIP KELP NORI");
    char path[1024];
    int length = snprintf(path, sizeof path, "%s/typography-%d.raw", directory, TANK_W);
    assert(length > 0 && length < (int)sizeof path);
    FILE *file = fopen(path, "wb"); assert(file);
    assert(fwrite(full_frame, sizeof *full_frame, TANK_W * TANK_H, file) == (size_t)TANK_W * TANK_H);
    assert(!fclose(file));
}

static void capture_fish_materials(const char *directory) {
    for (int accessories = 0; accessories < 2; accessories++) {
        ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
        for (int i = 0; i < TANK_W * TANK_H; i++) full_frame[i] = rgb565(0x102b34, 1);
        int count = accessories ? WEAR_COUNT - 1 : FISH_VARIETY_COUNT;
        for (int i = 0; i < count; i++) {
            fish_t f = help_tank.fish[0];
            float scale = TANK_W / 320.0f;
            f.x = (i % 2 ? 245 : 85) * scale;
            f.y = (accessories ? 45 + i / 2 * 72 : 25 + i / 2 * 46) * scale;
            f.size = (accessories ? 1.35f : .92f) * scale;
            f.stage = STAGE_ADULT; f.yaw = f.yaw_tail = 1; f.heading = 0;
            f.color = 0x69b6bf; f.fin = 0xb47faf; f.accent = 0xf0d399;
            f.hunger = f.stress = 0; f.speed = 0; f.traits = 0; f.pattern = PATTERN_PLAIN;
            f.variety = accessories ? FISH_CLASSIC : i;
            f.wearable = accessories ? i + 1 : WEAR_NONE; f.wear_colors = 0;
            draw_fish_core(&c, &f, 0, false, f.size);
            draw_text(&c, (int)(f.x - 58 * scale), (int)(f.y + 20 * scale), 1,
                      0xb6d3ce, accessories ? WEAR_NAMES[i + 1] : FISH_VARIETY_NAMES[i]);
        }
        char path[1024];
        int length = snprintf(path, sizeof path, "%s/fish-%s-%d.raw", directory,
                              accessories ? "accessories" : "bodies", TANK_W);
        assert(length > 0 && length < (int)sizeof path);
        FILE *file = fopen(path, "wb"); assert(file);
        assert(fwrite(full_frame, sizeof *full_frame, TANK_W * TANK_H, file) == (size_t)TANK_W * TANK_H);
        assert(!fclose(file));
    }
}

static void capture_content_raw(const char *directory, const char *name) {
    char path[1024];
    int length = snprintf(path, sizeof path, "%s/%s-%d.raw", directory, name, TANK_W);
    assert(length > 0 && length < (int)sizeof path);
    FILE *file = fopen(path, "wb"); assert(file);
    assert(fwrite(full_frame, sizeof *full_frame, (size_t)TANK_W * TANK_H, file) ==
           (size_t)TANK_W * TANK_H);
    assert(!fclose(file));
}

static void check_casino_story_art(const char *gallery) {
    tank_t t; tank_init(&t, 799); tank_new_population(&t);
    t.sd_balance = 100000;
    extern float casino_wheel_stop(int winner);
    for (int winner = 0; winner < 3; winner++) {
        float angle = -1.570796f - casino_wheel_stop(winner);
        int slot = (int)floorf(angle * 13 / 6.283185f);
        assert((slot == 12 ? 2 : slot % 2) == winner);
    }
    for (int surface = 0; surface < 13; surface++) {
        bool casino = surface < 7;
        if (casino) {
            render_casino_open();
            if (surface) render_games_tap(&t, render_frame_x(100 + (surface - 1) % 2 * 204),
                                         render_frame_y(110 + (surface - 1) / 2 * 76));
        } else {
            companion_open_section(COMPANION_SECTION_RPG);
            t.rpg.chapter = (uint8_t)(surface - 7);
        }
        for (int state = 0; state < (casino ? surface ? 3 : 1 : 3); state++) {
            if (casino && state == 1) {
                render_games_tap(&t, render_frame_x(350), render_frame_y(285));
                render_games_tick(.2f);
            } else if (casino && state == 2) {
                for (int i = 0; i < 80; i++) render_games_tick(.1f);
            } else if (!casino) t.rpg.step = (uint8_t)state;
            tank_t before = t;
            render_tile(0, 0); render_region(0, 0);
            if (casino) render_games(&t, full_frame, TANK_W);
            else companion_render(&t, full_frame, TANK_W);
            char name[64];
            snprintf(name, sizeof name, "%s-art-%d-%d", casino ? "casino" : "story",
                     casino ? surface : surface - 7, state);
            if (gallery) capture_content_raw(gallery, name);
            const int bands[] = {1, 17, 40};
            for (size_t band = 0; band < sizeof bands / sizeof bands[0]; band++)
                for (int row = 0; row < TANK_H; row += bands[band]) {
                    int height = TANK_H - row < bands[band] ? TANK_H - row : bands[band];
                    int length = TANK_W * height;
                    memset(tile_frame, 0, sizeof tile_frame);
                    tile_frame[0] = tile_frame[length + 1] = 0x96a5;
                    render_tile(row, height);
                    if (casino) render_games(&t, tile_frame + 1, TANK_W);
                    else companion_render(&t, tile_frame + 1, TANK_W);
                    assert(tile_frame[0] == 0x96a5 && tile_frame[length + 1] == 0x96a5);
                    assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W,
                                   (size_t)length * sizeof *full_frame));
                }
            assert(!memcmp(&t, &before, sizeof t));
        }
    }
    render_tile(0, 0); render_games_open();
    /* Creative practice pages must fit too: the header, lobby hint and result
     * line all change wording when no doubloons are at stake. */
    {
        profile_state_t saved = t.profile;
        creative_state_t saved_creative = t.creative;
        t.profile = (profile_state_t){.marker = 0x50524631u, .version = 1, .mode = GAME_MODE_CREATIVE, .chosen = 1, .reserved = 2};
        t.creative = (creative_state_t){0x43525631u, 1, 1, 0};
        assert(progression_creative(&t));
        menu_width = TANK_W;
        render_casino_open();
        for (int surface = 0; surface < 7; surface++) {
            render_casino_open();
            if (surface) render_games_tap(&t, render_frame_x(100 + (surface - 1) % 2 * 204),
                                          render_frame_y(110 + (surface - 1) / 2 * 76));
            for (int state = 0; state < (surface ? 3 : 1); state++) {
                if (surface && state == 1) {
                    render_games_tap(&t, render_frame_x(350), render_frame_y(285));
                    render_games_tick(.2f);
                } else if (surface && state == 2) {
                    /* Dive (page 5) holds its stake until SURFACE, so cash out to
                     * reach the practice result line; every other game settles on its own. */
                    if (surface == 5) render_games_tap(&t, render_frame_x(330), render_frame_y(234));
                    for (int i = 0; i < 80; i++) render_games_tick(.1f);
                }
                tank_t before = t;
                render_tile(0, 0); render_region(0, 0);
                char name[64];
                snprintf(name, sizeof name, "casino-creative-%d-%d", surface, state);
                menu_begin(name);
                render_games(&t, full_frame, TANK_W);
                menu_end(gallery);
                memset(tile_frame, 0, sizeof tile_frame);
                render_tile(0, 40);
                render_games(&t, tile_frame, TANK_W);
                assert(!memcmp(tile_frame, full_frame, (size_t)40 * TANK_W * sizeof *full_frame));
                assert(!memcmp(&t, &before, sizeof t));
            }
        }
        render_games_open();
        t.profile = saved; t.creative = saved_creative;
    }
    for (int variant = 0; variant < 4; variant++) {
        memset(&t.rpg, 0, sizeof t.rpg);
        t.rpg.chapter = variant ? 6 : 0;
        t.rpg.step = variant ? 0 : 1;
        t.rpg.outcome = variant ? (uint8_t)variant : 4;
        t.rpg.routes = variant == 3 ? 32 : 0;
        companion_open_section(COMPANION_SECTION_RPG);
        companion_render(&t, full_frame, TANK_W);
    }
    companion_polish_init(&t, true);
    for (int choice = 0; choice < 3; choice++) {
        memset(&t.rpg, 0, sizeof t.rpg);
        companion_open_section(COMPANION_SECTION_RPG);
        tank_t before = t;
        companion_tap(&t, render_frame_x(200), render_frame_y(241));
        companion_tap(&t, render_frame_x(200), render_frame_y(274));
        companion_tap(&t, render_frame_x(200), render_frame_y(308));
        assert(!memcmp(&t, &before, sizeof t));
        companion_tap(&t, render_frame_x(200), render_frame_y(258 + choice * 34));
        assert(companion_current_section() == COMPANION_SECTION_RPG_EVENT);
        assert(t.rpg.step == 1 && t.rpg.skills[choice] == 1);
        companion_render(&t, full_frame, TANK_W);
        if (gallery) {
            char name[32];
            snprintf(name, sizeof name, "story-art-result-%d", choice);
            capture_content_raw(gallery, name);
        }
    }
    puts("PASS: casino idle/play/result and six chapter vignettes preserve tank state and exact 1/17/40-row pixels; wheel pointer matches every winning color; all story prompts fit and choice/gap taps agree");
}

static void capture_new_content(const char *directory) {
    static const char *const names[DECOR_NEW_COUNT] = {
        "LIGHTHOUSE", "SAILBOAT", "ROPE COIL", "WHEEL", "CARGO CRATE",
        "DIVE BELL", "STONE BRIDGE", "PAGODA", "STONE LANTERN", "BONSAI",
        "TORII", "CRESCENT", "SPLIT GEODE", "AMMONITE", "CERAMIC MUSHROOMS",
        "SANDCASTLE", "ARROW SIGN", "SEABED MAILBOX", "PARCHMENT MAP", "SUBMARINE"
    };
    const uint16_t background = rgb565(0x102b34, 1);
    render_tile(0, 0); render_region(0, 0);
    ctx_t c = {.fb = full_frame, .stride = TANK_W, .dim = 1,
               .ox = 0, .oy = 0, .w = TANK_W, .h = TANK_H, .scaled = false};
    for (int item = 9; item < SD_ITEM_COUNT; item++) {
        if (!tank_decor_movable(item)) continue;
        for (int px = 0; px < TANK_W * TANK_H; px++) full_frame[px] = background;
        draw_ornament(&c, item, (TANK_W - tank_ornament_w(item)) / 2,
                      (TANK_H - tank_ornament_h(item)) / 2, 1, false, true, 0);
        char title[40];
        snprintf(title, sizeof title, "%d %s", item,
                 SD_IS_NEW_DECOR(item) ? names[item - SD_DECOR_FIRST] : SD_ITEMS[item].name);
        draw_text(&c, 4, 4, 1, 0xf1e8ca, title);
        char name[32];
        snprintf(name, sizeof name, "decoration-%02d", item);
        capture_content_raw(directory, name);
    }
    if (TANK_W == 320) {
        enum { CELL_W = 120, CELL_H = 72, SHEET_W = 5 * CELL_W, SHEET_H = 4 * CELL_H };
        static uint16_t sheet[SHEET_W * SHEET_H];
        static const char *const labels[DECOR_NEW_COUNT] = {
            "LIGHTHOUSE", "SAILBOAT", "ROPE COIL", "WHEEL", "CARGO CRATE",
            "DIVE BELL", "STONE BRIDGE", "PAGODA", "STONE LANTERN", "BONSAI",
            "TORII", "CRESCENT", "SPLIT GEODE", "AMMONITE", "MUSHROOMS",
            "SANDCASTLE", "ARROW SIGN", "MAILBOX", "PARCHMENT MAP", "SUBMARINE"
        };
        ctx_t sheet_ctx = {.fb = sheet, .stride = SHEET_W, .dim = 1,
                           .ox = 0, .oy = 0, .w = SHEET_W, .h = SHEET_H, .scaled = false};
        for (int px = 0; px < SHEET_W * SHEET_H; px++) sheet[px] = background;
        for (int i = 0; i < DECOR_NEW_COUNT; i++) {
            /* Each cell: centered ID, centered full name, then the 40x40 ornament. */
            int x = (i % 5) * CELL_W, y = (i / 5) * CELL_H;
            char id[4];
            snprintf(id, sizeof id, "%d", SD_DECOR_FIRST + i);
            const char *lines[2] = {id, labels[i]};
            for (int line = 0; line < 2; line++) {
                int width = text_w(lines[line], 1);
                assert(width <= CELL_W - 4);
                draw_text(&sheet_ctx, x + (CELL_W - width) / 2, y + 2 + line * 10, 1,
                          line ? 0xf1e8ca : 0xf1d89b, lines[line]);
            }
            draw_ornament_icon(&sheet_ctx, SD_DECOR_FIRST + i, x + (CELL_W - 40) / 2,
                               y + 23, 40, true, 0);
        }
        char path[1024];
        int length = snprintf(path, sizeof path, "%s/new-decoration-contact-%dx%d.raw",
                              directory, SHEET_W, SHEET_H);
        assert(length > 0 && length < (int)sizeof path);
        FILE *file = fopen(path, "wb"); assert(file);
        assert(fwrite(sheet, sizeof *sheet, (size_t)SHEET_W * SHEET_H, file) ==
               (size_t)SHEET_W * SHEET_H);
        assert(!fclose(file));
    }

    static const char *const wearable_names[WEAR_COUNT - WEAR_SAILOR] = {
        "SAILOR", "PIRATE", "BERET", "SUNHAT", "VIKING", "SCARF"
    };
    const float tank_scale = (float)TANK_W / 240.0f;
    for (int readable = 0; readable < 2; readable++) {
        for (int px = 0; px < TANK_W * TANK_H; px++) full_frame[px] = background;
        for (int i = 0; i < WEAR_COUNT - WEAR_SAILOR; i++) {
            int column = i % 3, row = i / 3;
            fish_t f = help_tank.fish[0];
            f.x = (column * 2 + 1) * (float)TANK_W / 6;
            f.y = row ? TANK_H * 0.72f : TANK_H * 0.27f;
            f.size = tank_scale * (readable ? 1.35f : 1.0f);
            f.stage = STAGE_ADULT; f.yaw = f.yaw_tail = 1; f.heading = 0;
            f.color = 0x69b6bf; f.fin = 0xb47faf; f.accent = 0xf0d399;
            f.hunger = f.stress = f.speed = 0; f.traits = 0; f.pattern = PATTERN_PLAIN;
            f.variety = FISH_CLASSIC; f.wearable = WEAR_SAILOR + i; f.wear_colors = 0;
            draw_fish_core(&c, &f, 0, false, f.size);
            int label_y = (int)(f.y + 16 * f.size + 2);
            draw_text(&c, (int)f.x - text_w(wearable_names[i], 1) / 2,
                      label_y, 1, 0xb6d3ce, wearable_names[i]);
        }
        capture_content_raw(directory, readable ? "wearables-readable" : "wearables-tank-scale");
    }
}

static void check_tank_materials(void) {
    static const int items[] = {9, 10, 11, 12, 13, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
                               SD_SCENERY_GLASS, SD_SCENERY_BRAIN, SD_SCENERY_TIKI,
                               SD_SCENERY_BOTTLE, SD_SCENERY_ANEMONE, SD_SCENERY_TEAPOT,
                               43, 44, 45, 46, 47, 48, 49, 50, 51, 52,
                               53, 54, 55, 56, 57, 58, 59, 60, 61, 62};
    for (unsigned i = 0; i < sizeof items / sizeof *items; i++) {
        int item = items[i], width = tank_ornament_w(item), height = tank_ornament_h(item);
        uint16_t colors[64];
        int count = 0, painted = 0, transparent = 0, limit = tank_decor_grand(item) ? 64 : 32;
        for (int y = -1; y <= height; y++) for (int x = -1; x <= width; x++) {
            uint32_t rgb = ornament_pixel(item, x, y);
            assert(rgb == ornament_pixel(item, x, y));
            if (x >= 0 && y >= 0 && x < width && y < height) {
                if (item == 25) {
                    int tube = x / 13, cx = tube * 13 + 6;
                    int top = tube == 1 ? 3 : tube == 0 ? 14 : 9;
                    assert(!!rgb == (y >= top && y <= 37 && abs(x - cx) <= 5));
                } else if (item == 27) {
                    int dx = x - 20, dy = y - 22;
                    assert(!!rgb == ((y >= 32 && y <= 37 && abs(dx) < 18) ||
                                     (dx * dx + dy * dy <= 225 && y >= 7)));
                }
            }
            if (x < 0 || y < 0 || x >= width || y >= height) assert(!rgb);
            else if (!rgb) transparent++;
            else {
                painted++;
                uint16_t color = rgb565(rgb, 1), dark = rgb565(rgb, 0.2f);
                assert((dark >> 11) <= (color >> 11));
                assert(((dark >> 5) & 63) <= ((color >> 5) & 63));
                assert((dark & 31) <= (color & 31));
                int k = 0;
                while (k < count && colors[k] != color) k++;
                if (k == count) {
                    assert(count < limit);
                    colors[count++] = color;
                }
            }
        }
        assert(painted > 40 && transparent > 0);
        assert(count >= (SD_IS_NEW_DECOR(item) ? 7 : 4));
    }
    assert(!ornament_pixel(20, 29, 35)); /* The stone arch is still a real opening. */
    assert(ornament_pixel(9, 23, 23) != ornament_pixel(9, 21, 23)); /* Recessed latch. */
    assert(ornament_pixel(26, 11, 10) != ornament_pixel(26, 12, 10)); /* Hoop rivet. */
    static const struct { int item, x0, y0, x1, y1; } details[] = {
        {25, 19, 5, 15, 5},  /* Recessed sponge mouth and lit lip. */
        {27, 24, 19, 24, 18}, /* Glass reflection behind brass grille. */
        {44, 24, 13, 24, 14}, /* Sewn sail seam. */
        {45, 20, 17, 20, 18}, /* Braided rope. */
        {46, 20, 18, 23, 18}, /* Brass wheel hub. */
        {47, 6, 12, 7, 12},   /* Iron corner rivet. */
        {48, 20, 18, 20, 21}, /* Porthole reflection. */
        {51, 20, 17, 19, 17}, /* Lantern window frame. */
        {52, 20, 31, 20, 32}, /* Planter lip and soil. */
        {54, 6, 18, 9, 18},   /* Crescent bevel. */
        {55, 20, 21, 20, 16}, /* Geode cavity and facets. */
        {56, 17, 19, 20, 20}, /* Fossil spiral and chamber. */
        {57, 17, 9, 20, 9},   /* Glazed mushroom spot. */
        {58, 20, 19, 21, 19}, /* Castle arrow slit. */
        {59, 13, 14, 14, 14}, /* Carved fish eye. */
        {60, 14, 20, 14, 21}, /* Envelope fold. */
        {61, 29, 17, 28, 17}, /* Map compass rose. */
        {62, 10, 24, 10, 25}  /* Submarine window reflection. */
    };
    int lost_details = 0;
    for (unsigned i = 0; i < sizeof details / sizeof *details; i++) {
        uint32_t a = ornament_pixel(details[i].item, details[i].x0, details[i].y0);
        uint32_t b = ornament_pixel(details[i].item, details[i].x1, details[i].y1);
        if (!a || !b || rgb565(a, 1) == rgb565(b, 1)) {
            fprintf(stderr, "Decoration %d lost its defining detail (%06x / %06x)\n", details[i].item, a, b);
            lost_details++;
        }
    }
    assert(!lost_details);
    assert(!ornament_pixel(49, 68, 60));   /* the bridge arch is open to swim under */
    assert(!ornament_pixel(53, 56, 60));   /* and so is the torii, between its posts */
    assert(rgb565(ornament_pixel(43, 28, 20), 1) != rgb565(ornament_pixel(43, 31, 20), 1)); /* lamp and mullion */
    assert(rgb565(ornament_pixel(49, 68, 10), 1) != rgb565(ornament_pixel(49, 68, 11), 1)); /* parapet cap */
    assert(rgb565(ornament_pixel(50, 44, 28), 1) != rgb565(ornament_pixel(50, 44, 29), 1)); /* shoji lattice */
    assert(rgb565(ornament_pixel(53, 56, 15), 1) != rgb565(ornament_pixel(53, 56, 17), 1)); /* plaque border */
    assert(tank_ornament_h(43) >= 120 && tank_ornament_w(49) >= 120);
    assert(tank_ornament_h(50) >= 110 && tank_ornament_w(53) >= 100);
    assert(!ornament_pixel(54, 27, 16));
    bool work_enabled = g_work_enabled;
    render_work_caches(true);
    tank_t t = {0};
    for (int item = SD_DECOR_FIRST; item < SD_DECOR_FIRST + DECOR_NEW_COUNT; item++) {
        if (tank_decor_grand(item)) continue;   /* drawn live, too big for the 40 px cache */
        t.inventory.extra[0].item = t.inventory.extra[1].item = (uint8_t)(item + 1);
        ornament_select(&t);
        const ornament_art_t *art = ornament_art(item);
        assert(art && art->width == 40 && art->height == 40 && !g_ornament_failed);
        for (int y = -1; y <= 40; y++) for (int x = -1; x <= 40; x++)
            assert(ornament_cached_pixel(item, x, y) == ornament_pixel(item, x, y));
    }
    render_work_caches(false);
    render_work_caches(work_enabled);
}

static void draw_test_effect(ctx_t *c, int kind, int pose) {
    static const int widths[] = {20, 28, 22, 40, 12}, heights[] = {15, 15, 10, 24, 19};
    if (kind < VISITOR_SPECIES) {
        theme_detail_t d = {.x = 32, .y = 40, .w = widths[kind], .h = heights[kind],
                            .kind = 4 + kind, .pose = pose};
        theme_detail_draw(c, &d);
    } else if (kind == 5 || kind == 6) {
        bubble_t b = {.x = 40.3f, .y = 48.7f, .column = kind == 6};
        draw_water_bubble(c, &b);
    } else {
        tank_t food = help_tank;
        food.food[0].x = 40.3f; food.food[0].y = 48.7f;
        draw_food_pellet(c, &food, 0);
    }
}

static void check_aquarium_effects(void) {
    static const int widths[] = {20, 28, 22, 40, 12}, heights[] = {15, 15, 10, 24, 19};
    for (int kind = 0; kind < 8; kind++) for (int pose = 0; pose < 2; pose++)
        for (int night = 0; night < 2; night++) {
            render_tile(0, 0);
            memset(full_frame, 0x26, sizeof full_frame);
            ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = night ? .45f : 1};
            draw_test_effect(&c, kind, pose);
            int changed = 0;
            for (int y = 0; y < TANK_H; y++) for (int x = 0; x < TANK_W; x++)
                if (full_frame[y * TANK_W + x] != 0x2626) {
                    changed++;
                    if (kind < VISITOR_SPECIES)
                        assert(x >= 32 && x < 32 + widths[kind] && y >= 40 && y < 40 + heights[kind]);
                    else assert(x >= 35 && x <= 45 && y >= 43 && y <= 53);
                }
            assert(changed >= 4);
            for (int row = 0; row < TANK_H; row++) {
                memset(tile_frame, 0x26, sizeof tile_frame);
                ctx_t tile = c; tile.fb = tile_frame + 1; tile.oy = row; tile.h = 1;
                tile_frame[0] = tile_frame[TANK_W + 1] = 0xc59a;
                draw_test_effect(&tile, kind, pose);
                assert(tile_frame[0] == 0xc59a && tile_frame[TANK_W + 1] == 0xc59a);
                assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W, TANK_W * sizeof *full_frame));
            }
        }
    render_tile(0, 0);
    tank_t t = help_tank;
    t.tool = TOOL_SPONGE; t.drag_has_prev = true; t.drag_dist = 100;
    t.drag_px = 40; t.drag_py = 50; t.wipe_sounded = false; t.slash_cut = false;
    memset(full_frame, 0, sizeof full_frame);
    draw_care_stroke(&t, full_frame, TANK_W);
    for (int i = 0; i < TANK_W * TANK_H; i++) assert(!full_frame[i]);
    t.wipe_sounded = true;
    assert(!care_stroke_visible(&t));
    tank_t before = t;
    draw_care_stroke(&t, full_frame, TANK_W);
    assert(!memcmp(&t, &before, sizeof t));
    for (int i = 0; i < TANK_W * TANK_H; i++) assert(!full_frame[i]);
    t.drag_has_prev = false; assert(!care_stroke_visible(&t));
    t.drag_has_prev = true; t.tool = TOOL_SCISSORS;
    assert(!care_stroke_visible(&t));
    t.slash_cut = true; assert(!care_stroke_visible(&t));
    draw_care_stroke(&t, full_frame, TANK_W);
    for (int i = 0; i < TANK_W * TANK_H; i++) assert(!full_frame[i]);
    t.tool = TOOL_HAND; assert(!care_stroke_visible(&t));
}

static void capture_aquarium_details(const char *directory) {
    static const char *const names[] = {"DRIFTER", "SEA TURTLE", "GHOST FISH", "MANTA", "LANTERN SQUID"};
    static const int widths[] = {20, 28, 22, 40, 12}, heights[] = {15, 15, 10, 24, 19};
    ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
    for (int i = 0; i < TANK_W * TANK_H; i++) full_frame[i] = rgb565(0x102b34, 1);
    for (int kind = 0; kind < VISITOR_SPECIES; kind++) {
        for (int pose = 0; pose < 2; pose++) {
            theme_detail_t d = {.x = 20 + pose * 66, .y = 6 + kind * 29,
                .w = widths[kind], .h = heights[kind], .kind = 4 + kind, .pose = pose};
            theme_detail_draw(&c, &d);
        }
        draw_text(&c, 140, 12 + kind * 29, 1, 0xb6d3ce, names[kind]);
    }
    tank_t food = help_tank;
    food.food[0].x = 25; food.food[0].y = 155;
    draw_food_pellet(&c, &food, 0);
    bubble_t b = {.x = 45, .y = 155, .column = true};
    draw_water_bubble(&c, &b);
    b.x = 60; b.column = false; draw_water_bubble(&c, &b);
    tank_t t = help_tank;
    t.drag_has_prev = true; t.drag_dist = 100; t.drag_px = 85; t.drag_py = 155;
    t.tool = TOOL_SPONGE; t.wipe_sounded = true;
    draw_care_stroke(&t, full_frame, TANK_W);
    t.drag_px = 105; t.tool = TOOL_SCISSORS; t.slash_cut = true;
    draw_care_stroke(&t, full_frame, TANK_W);
    draw_text(&c, 140, 152, 1, 0xb6d3ce, "CARE DETAILS");
    char path[1024];
    int length = snprintf(path, sizeof path, "%s/aquarium-details-%d.raw", directory, TANK_W);
    assert(length > 0 && length < (int)sizeof path);
    FILE *file = fopen(path, "wb"); assert(file);
    assert(fwrite(full_frame, sizeof *full_frame, TANK_W * TANK_H, file) == (size_t)TANK_W * TANK_H);
    assert(!fclose(file));
}

static void check_care_scene_cache(void) {
    size_t bytes = (size_t)TANK_W * TANK_H * sizeof(uint16_t);
    uint16_t *scene = calloc(1, bytes), *baseline = malloc(bytes);
    uint32_t *dirty = calloc(RENDER_DIRTY_WORDS, sizeof *dirty);
    assert(scene && baseline && dirty);
    for (int night = 0; night < 2; night++) {
        tank_t t = help_tank;
        t.night = night != 0; t.n_fish = 0; t.clock_requested = false;
        t.aquariums.clock_theme = CLOCK_OFF; t.tool = TOOL_SPONGE;
        t.drag_has_prev = false;
        render_tile(0, 0); render_region(0, 0);
        render_set_scene_cache(scene); render_set_dirty_mask(dirty);
        render_tank(&t, full_frame, TANK_W);
        memcpy(baseline, full_frame, bytes);
        for (int frame = 0; frame < 10; frame++) {
            unsigned epoch; const uint16_t *background = render_scene_buf(&epoch);
            for (int y = 0; y < TANK_H; y++) for (int x = 0; x < TANK_W; x++)
                if (dirty[y * DIRTY_WORDS_PER_ROW + (x >> 5)] & (1u << (x & 31)))
                    full_frame[y * TANK_W + x] = background[y * TANK_W + x];
            render_fb_primed(full_frame, epoch);
            t.tool = frame < 5 ? TOOL_SPONGE : TOOL_SCISSORS;
            t.drag_has_prev = frame > 0 && frame < 9; t.drag_dist = 100;
            t.drag_px = 40 + frame * 10; t.drag_py = 70 + frame * 3;
            t.wipe_sounded = frame >= 2; t.slash_cut = frame >= 6;
            render_tank(&t, full_frame, TANK_W);
            memcpy(repeated, baseline, bytes);
            render_set_dirty_mask(NULL);
            draw_care_stroke(&t, repeated, TANK_W);
            render_set_dirty_mask(dirty);
            assert(!memcmp(full_frame, repeated, bytes));
        }
    }
    render_set_scene_cache(NULL); render_set_dirty_mask(NULL);
    free(scene); free(baseline); free(dirty);
}

static void check_game_help(void) {
    for (int game = 0; game < 18; game++) for (int paused = 0; paused < 2; paused++) {
        memset(&g_game, 0, sizeof g_game);
        g_game.page = g_game.kind = game_kinds[game];
        g_game.help = !paused;
        g_game.paused = paused != 0;
        render_tile(0, 0);
        render_games(&help_tank, full_frame, TANK_W);
        g_game.score = 999;
        g_game.hp = 5;
        g_game.wave = 5;
        g_game.moves = 22;
        g_game.left = 30;
        g_game.travel = 17;
        memset(g_game.board, 2, sizeof g_game.board);
        render_games(&help_tank, repeated, TANK_W);
        assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * sizeof *full_frame));
        /* Outside the unchanged panel, only the header/footer may be visible. */
        for (int row = 46 * TANK_H / PAGE_H; row < 339 * TANK_H / PAGE_H; row++) {
            for (int col = 0; col < TANK_W; col++) {
                int px = col * PAGE_W / TANK_W, py = row * PAGE_H / TANK_H;
                if (px < 22 || px > 425 || py < 92 || py > 330) {
                    if (full_frame[row * TANK_W + col] != rgb565(MSP_INK, 1))
                        fprintf(stderr, "Help leak game %d paused %d at %d,%d (page %d,%d)\n",
                                game, paused, col, row, px, py);
                    assert(full_frame[row * TANK_W + col] == rgb565(MSP_INK, 1));
                }
            }
        }
        for (int row = 0; row < TANK_H; row += 17) {
            int height = TANK_H - row < 17 ? TANK_H - row : 17;
            render_tile(row, height);
            render_games(&help_tank, tile_frame, TANK_W);
            assert(!memcmp(tile_frame, full_frame + row * TANK_W,
                           (size_t)TANK_W * height * sizeof *full_frame));
        }
        render_tile(0, 0);
    }
}

static void check_puzzle_games(void) {
    for (int relaxed = 0; relaxed < 2; relaxed++) {
        g_game_relaxed = relaxed != 0;
        for (int trial = 0; trial < 24; trial++) {
            game_start(GAME_LIGHTHOUSE);
            uint32_t rows[16];
            for (int i = 0; i < 16; i++) {
                rows[i] = (uint32_t)g_game.board[i] << 16;
                for (int j = 0; j < 16; j++)
                    if (abs(i % 4 - j % 4) + abs(i / 4 - j / 4) <= 1) rows[i] |= 1u << j;
            }
            int pivots[16], rank = 0;
            for (int col = 0; col < 16; col++) {
                int pivot = rank;
                while (pivot < 16 && !(rows[pivot] & (1u << col))) pivot++;
                if (pivot == 16) continue;
                uint32_t swap = rows[rank]; rows[rank] = rows[pivot]; rows[pivot] = swap;
                for (int i = 0; i < 16; i++) if (i != rank && rows[i] & (1u << col)) rows[i] ^= rows[rank];
                pivots[rank++] = col;
            }
            for (int i = rank; i < 16; i++) assert(!(rows[i] & (1u << 16)));
            for (int i = 0; i < rank; i++) if (rows[i] & (1u << 16)) {
                int cell = pivots[i];
                game_practice_tap(137 + cell % 4 * 56, 121 + cell / 4 * 48);
            }
            assert(g_game.page == GAME_RESULT && g_game.score == 16 && g_game.reward >= 6 && g_game.reward <= 10);
            game_start(GAME_SLIDE);
            assert(!game_slide_solved());
            int inversions = 0;
            for (int i = 0; i < 9; i++) for (int j = i + 1; j < 9; j++)
                if (g_game.board[i] && g_game.board[j] && g_game.board[i] > g_game.board[j]) inversions++;
            assert(!(inversions & 1)); /* Legal shuffles preserve solvability. */
        }
        game_start(GAME_SLIDE);
        for (int i = 0; i < 9; i++) g_game.board[i] = (uint8_t)((i + 1) % 9);
        g_game.board[7] = 0; g_game.board[8] = 8;
        game_practice_tap(157, 129); /* Nonadjacent tiles cannot teleport. */
        assert(!g_game.moves);
        game_practice_tap(285, 257);
        assert(g_game.page == GAME_RESULT && g_game.moves == 1 && g_game.reward == 10);

        game_start(GAME_SONAR);
        assert(g_game.remaining == (relaxed ? 20 : 15));
        int probes = g_game.remaining;
        for (int i = 0; i < 25; i++) if (g_game.board[i] == 1) {
            game_practice_tap(133 + i % 5 * 44, 127 + i / 5 * 36);
            assert(g_game.remaining == --probes);
            game_practice_tap(133 + i % 5 * 44, 127 + i / 5 * 36);
            assert(g_game.remaining == probes);
        }
        assert(g_game.page == GAME_RESULT && g_game.score == 25 && g_game.reward == 8);
        game_start(GAME_SONAR);
        for (int i = 0; i < 25 && g_game.page != GAME_RESULT; i++) if (!g_game.board[i])
            game_practice_tap(133 + i % 5 * 44, 127 + i / 5 * 36);
        assert(g_game.page == GAME_RESULT && g_game.remaining == 0 && !g_game.score);

        game_start(GAME_MERGE);
        memset(g_game.board, 0, sizeof g_game.board);
        for (int i = 0; i < 4; i++) g_game.board[i] = 1;
        game_merge_move(0);
        assert(g_game.board[0] == 2 && g_game.board[1] == 2 && g_game.score == 8);
        game_start(GAME_MERGE);
        memset(g_game.board, 0, sizeof g_game.board);
        g_game.board[0] = 1; g_game.board[1] = 2;
        game_merge_move(0);
        assert(g_game.board[0] == 1 && g_game.board[1] == 2 && !g_game.board[2] && !g_game.moves);
        for (int i = 0; i < 16; i++) g_game.board[i] = (uint8_t)(1 + (i % 4 + i / 4) % 2);
        game_merge_move(0);
        assert(g_game.page == GAME_RESULT && !g_game.reward);
        game_start(GAME_MERGE);
        memset(g_game.board, 0, sizeof g_game.board);
        g_game.board[0] = g_game.board[1] = 10;
        game_merge_move(0);
        assert(g_game.page == GAME_RESULT && g_game.board[0] == 11 && g_game.score == 2048);
        for (int direction = 0; direction < 4; direction++) {
            game_start(GAME_MERGE);
            memset(g_game.board, 0, sizeof g_game.board);
            g_game.board[game_merge_cell(direction, 1, 2)] = 1;
            g_game.board[game_merge_cell(direction, 1, 3)] = 1;
            game_merge_move(direction);
            assert(g_game.board[game_merge_cell(direction, 1, 0)] == 2 && g_game.score == 4);
        }

        game_start(GAME_STACK);
        game_practice_tap(224, 312);
        assert(g_game.remaining == 8 && g_game.rounds == 1);
        while (g_game.page != GAME_RESULT) {
            g_game.px = g_game.board[g_game.rounds * 2];
            game_practice_tap(224, 312);
        }
        assert(g_game.rounds == 12 && g_game.score == 128 && g_game.reward == 9);
        game_start(GAME_STACK);
        g_game.remaining = 1; g_game.board[1] = 5;
        game_practice_tap(224, 312);
        assert(g_game.page == GAME_RESULT && !g_game.score);

        game_start(GAME_ECHO);
        g_game.help = false;
        for (int length = 1; length <= 12; length++) {
            game_practice_tap(138, 149);
            assert(g_game.launched); /* Taps during playback are ignored. */
            for (int n = 0; n < 60 && g_game.launched; n++) render_games_tick(0.25f);
            assert(!g_game.launched);
            for (int i = 0; i < length; i++) {
                int pad = g_game.cards[i];
                game_practice_tap(138 + pad % 2 * 160, 149 + pad / 2 * 90);
            }
            assert(g_game.score == length);
        }
        assert(g_game.page == GAME_RESULT && g_game.reward == 10);
        game_start(GAME_ECHO);
        g_game.launched = false;
        int wrong = (g_game.cards[0] + 1) % 4;
        game_practice_tap(138 + wrong % 2 * 160, 149 + wrong / 2 * 90);
        assert(g_game.page == GAME_RESULT && !g_game.score);
    }
    g_game_relaxed = false;
}

static void games_tap_page(float x, float y) {
    render_games_tap(&help_tank, x * TANK_W / PAGE_W, y * TANK_H / PAGE_H);
}

static bool architect_search(int from, int left) {
    if (!left) {
        for (int line = 0; line < 10; line++) {
            int n = 0;
            for (int k = 0; k < 5; k++) n += g_game.board[line < 5 ? line * 5 + k : k * 5 + line - 5] == 1;
            if (n != g_game.cards[line]) return false;
        }
        return true;
    }
    for (int i = from; i < 25; i++) {
        if (g_game.board[i] == 3) continue;
        bool ok = true;
        for (int j = 0; j < 25 && ok; j++)
            if (g_game.board[j] == 1 && abs(i % 5 - j % 5) <= 1 && abs(i / 5 - j / 5) <= 1) ok = false;
        if (!ok) continue;
        g_game.board[i] = 1;
        if (architect_search(i + 1, left - 1)) return true;
        g_game.board[i] = 0;
    }
    return false;
}

static void check_runner_and_architect(void) {
    for (int relaxed = 0; relaxed < 2; relaxed++) {
        g_game_relaxed = relaxed != 0;
        game_start(GAME_RUNNER);
        g_game.help = false;
        float start = g_game.foes[0].x;
        for (int i = 0; i < 20; i++) render_games_tick(0.05f);
        assert(!g_game.launched && g_game.foes[0].x == start && g_game.hp == 3);
        games_tap_page(224, 200);
        assert(g_game.launched && g_game.vy < 0);
        /* an autopilot that pulses when it falls below the next gap clears the course */
        for (int step = 0; step < 6000 && g_game.page == GAME_RUNNER; step++) {
            int next = 0;
            for (int i = 0; i < 3; i++) {
                bool ahead = g_game.foes[i].x > 104 - 30;
                bool best = g_game.foes[next].x <= 104 - 30 || g_game.foes[i].x < g_game.foes[next].x;
                if (ahead && best) next = i;
            }
            if (g_game.by > g_game.foes[next].y + 6 && g_game.vy > -40) games_tap_page(224, 200);
            render_games_tick(0.02f);
        }
        assert(g_game.page == GAME_RESULT && g_game.rounds == 18 && g_game.hp > 0);
        assert(g_game.score >= 18 + g_game.hp * 2 && g_game.reward >= 4 && g_game.reward <= 10);
        /* never tapping again: the sand scrapes the hull until the run ends */
        game_start(GAME_RUNNER);
        g_game.help = false;
        games_tap_page(224, 200);
        for (int step = 0; step < 2000 && g_game.page == GAME_RUNNER; step++) render_games_tick(0.05f);
        assert(g_game.page == GAME_RESULT && g_game.hp <= 0 && g_game.rounds < 18);
    }
    g_game_relaxed = false;
    int fallbacks = 0;
    for (int round = 0; round < 12; round++) {
        game_start(GAME_ARCHITECT);
        g_game.help = false;
        int rows = 0, cols = 0, rocks = 0;
        for (int i = 0; i < 5; i++) { rows += g_game.cards[i]; cols += g_game.cards[5 + i]; }
        for (int i = 0; i < 25; i++) { assert(g_game.board[i] == 0 || g_game.board[i] == 3); rocks += g_game.board[i] == 3; }
        assert(rows == 6 && cols == 6 && rocks == 2);
        {
            uint8_t put[25] = {0};
            int row[5] = {0}, col[5] = {0};
            assert(arch_solutions(g_game.board, g_game.cards, put, 0, ARCH_CORALS, row, col) == 1);
            if (g_game.board[21] == 3 && g_game.board[23] == 3 && g_game.cards[0] == 3 && g_game.cards[2] == 3) fallbacks++;
        }
        uint8_t start[25];
        memcpy(start, g_game.board, sizeof start);
        assert(architect_search(0, 6));
        uint8_t solution[25];
        memcpy(solution, g_game.board, sizeof solution);
        memcpy(g_game.board, start, sizeof start);
        int rock = 0;
        while (start[rock] != 3) rock++;
        games_tap_page(99 + rock % 5 * 50 + 20, 100 + rock / 5 * 38 + 16);
        assert(g_game.board[rock] == 3 && !g_game.moves);
        int first = -1, last = -1;
        for (int i = 0; i < 25; i++) if (solution[i] == 1) { if (first < 0) first = i; last = i; }
        if (round == 0) {
            /* tapping cycles coral > mark > empty; CLEAR empties the board */
            games_tap_page(99 + first % 5 * 50 + 20, 100 + first / 5 * 38 + 16);
            assert(g_game.board[first] == 1 && g_game.moves == 1);
            games_tap_page(99 + first % 5 * 50 + 20, 100 + first / 5 * 38 + 16);
            assert(g_game.board[first] == 2);
            games_tap_page(99 + first % 5 * 50 + 20, 100 + first / 5 * 38 + 16);
            assert(g_game.board[first] == 0 && g_game.moves == 1);
            games_tap_page(99 + first % 5 * 50 + 20, 100 + first / 5 * 38 + 16);
            games_tap_page(80, 312);
            assert(!g_game.board[first] && g_game.page == GAME_ARCHITECT);
            g_game.moves = 0;
        }
        for (int i = 0; i < 25; i++) if (solution[i] == 1) {
            assert(g_game.page == GAME_ARCHITECT);
            games_tap_page(99 + i % 5 * 50 + 20, 100 + i / 5 * 38 + 16);
        }
        assert(g_game.page == GAME_RESULT && g_game.score == 40 && g_game.reward == 10);
        (void)last;
    }
    assert(fallbacks <= 1);   /* random deals, each with exactly one answer */
    /* touching corals never solve, and GIVE UP scores only the clues met */
    game_start(GAME_ARCHITECT);
    g_game.help = false;
    memset(g_game.board, 0, 25);
    games_tap_page(99 + 20, 100 + 16);
    games_tap_page(99 + 50 + 20, 100 + 16);
    assert(g_game.page == GAME_ARCHITECT && g_game.board[0] == 1 && g_game.board[1] == 1);
    games_tap_page(360, 312);
    assert(g_game.page == GAME_RESULT && g_game.score <= 10 && g_game.reward <= 2);
}

static void check_puzzle_rewards(void) {
    for (int game = 12; game < 18; game++) {
        assert(!companion_game_reward(game, 0, 0));
        assert(!companion_game_reward(game, -1, 10));
        assert(!companion_game_reward(game, 10, -1));
        game_start(game_kinds[game]);
        game_finish();
        assert(!g_game.reward);
    }
    assert(!companion_game_reward(12, 15, 1));
    assert(!companion_game_reward(12, 16, 0));
    assert(companion_game_reward(12, 16, 30) == 6);
    assert(companion_game_reward(12, 16, 16) == 8);
    assert(companion_game_reward(12, 16, 8) == 10);
    assert(!companion_game_reward(13, 7, 1));
    assert(companion_game_reward(13, 8, 100) == 6);
    assert(companion_game_reward(13, 8, 40) == 8);
    assert(companion_game_reward(13, 8, 20) == 10);
    assert(!companion_game_reward(14, 5, 1));
    assert(companion_game_reward(14, 10, 2) == 2);
    assert(!companion_game_reward(15, 127, 10));
    assert(companion_game_reward(15, 128, 10) == 1);
    assert(!companion_game_reward(16, 29, 10));
    assert(companion_game_reward(16, 30, 10) == 2);
    assert(!companion_game_reward(17, 2, 10));
    assert(companion_game_reward(17, 3, 10) == 1);
    for (int game = 14; game < 18; game++)
        assert(companion_game_reward(game, INT_MAX, INT_MAX) == 10);
}

static void check_creative_games(void) {
    profile_state_t profile = help_tank.profile;
    help_tank.profile = (profile_state_t){.marker = 0x50524631u, .version = 1,
        .mode = GAME_MODE_CREATIVE, .chosen = 1, .reserved = 2};
    help_tank.creative = (creative_state_t){0x43525631u, 1, 1, 0};
    assert(progression_creative(&help_tank));
    tank_t before = help_tank;
    for (int game = 0; game < 18; game++) {
        int score = game == 12 ? 16 : game == 13 ? 8 : 40;
        int reward = game >= 12 ? companion_game_reward(game, score, 12) : 10;
        assert(!companion_game_claim(&help_tank, game, score, 12, reward, false));
        assert(!memcmp(&help_tank, &before, sizeof before));
        game_start(game_kinds[game]);
        g_game.help = false;
        render_games_tick(0.25f);
        render_games_tap(&help_tank, 224.0f * TANK_W / PAGE_W, 180.0f * TANK_H / PAGE_H);
        render_games(&help_tank, full_frame, TANK_W);
        assert(!memcmp(&help_tank, &before, sizeof before));
        g_game.score = 40; g_game.moves = 12;
        game_finish();
        render_games(&help_tank, full_frame, TANK_W);
        render_games_tap(&help_tank, 224.0f * TANK_W / PAGE_W, 226.0f * TANK_H / PAGE_H);
        assert(!memcmp(&help_tank, &before, sizeof before));
        assert(!g_game.claimed && !g_game.save_failed && !g_game.discard);
        render_games_tap(&help_tank, 380.0f * TANK_W / PAGE_W, 20.0f * TANK_H / PAGE_H);
        assert(g_game.page == GAME_MENU);
    }
    memset(&help_tank.creative, 0, sizeof help_tank.creative);
    help_tank.profile = profile;
}

static void check_practice_render(void) {
    for (int game = 12; game < 18; game++) {
        game_start(game_kinds[game]);
        g_game.help = false;
        render_games_tick(0.25f);
        unsigned char before[sizeof g_game];
        memcpy(before, &g_game, sizeof before);
        render_tile(0, 0);
        render_games(&help_tank, full_frame, TANK_W);
        render_games(&help_tank, repeated, TANK_W);
        assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * sizeof *full_frame));
        for (int row = 0; row < TANK_H; row += 17) {
            int height = TANK_H - row < 17 ? TANK_H - row : 17;
            render_tile(row, height);
            render_games(&help_tank, tile_frame, TANK_W);
            assert(!memcmp(tile_frame, full_frame + row * TANK_W, (size_t)TANK_W * height * sizeof *full_frame));
        }
        assert(!memcmp(before, &g_game, sizeof before));
        render_tile(0, 0);
    }
}

const icon_t *icons_resolve(const icon_t *icon) {
    static icon_t view;
    size_t count = (size_t)icon->w * icon->h;
    assert(icon->offset <= icon_bank_bytes);
    assert(count * 3 <= icon_bank_bytes - icon->offset);
    view = *icon;
    view.rgb = (const uint16_t *)((const uint8_t *)icon_bank + icon->offset);
    view.a = (const uint8_t *)view.rgb + count * 2;
    return &view;
}

static void draw_wrapper(uint16_t *fb, int x, int y, int kind, int item, bool lit, int size) {
    if (kind) render_decor_thumbnail(fb, TANK_W, x, y, size, item, lit);
    else render_visitor_portrait(fb, TANK_W, x, y, item, lit);
}

static void check_wrapper(int x, int y, int kind, int item, bool lit, int size) {
    const uint16_t background = 0x1843, guard = 0xc59a;
    int count = TANK_W * TANK_H;
    for (int p = 0; p < count; p++) full_frame[p] = repeated[p] = background;
    render_tile(0, 0);
    draw_wrapper(full_frame, x, y, kind, item, lit, size);
    draw_wrapper(repeated, x, y, kind, item, lit, size);
    assert(!memcmp(full_frame, repeated, (size_t)count * sizeof *full_frame));
    int width = kind ? size : 40, height = kind ? size : 24;
    int left = x * TANK_W / PAGE_W, top = y * TANK_H / PAGE_H;
    int right = (x + width - 1) * TANK_W / PAGE_W;
    int bottom = (y + height - 1) * TANK_H / PAGE_H;
    for (int row = 0; row < TANK_H; row++) for (int col = 0; col < TANK_W; col++)
        if (col < left || col > right || row < top || row > bottom) {
            if (full_frame[row * TANK_W + col] != background)
                fprintf(stderr, "Thumbnail overflow: kind %d item %d size %d at %d,%d, pixel %d,%d\n",
                        kind, item, size, x, y, col, row);
            assert(full_frame[row * TANK_W + col] == background);
        }
    for (int tile_height = 1; tile_height <= 17; tile_height += 16) {
        for (int row = 0; row < TANK_H; row += tile_height) {
            int height_now = TANK_H - row < tile_height ? TANK_H - row : tile_height;
            int length = TANK_W * height_now;
            for (int p = 0; p < length + 2; p++) tile_frame[p] = guard;
            for (int p = 1; p <= length; p++) tile_frame[p] = background;
            render_tile(row, height_now);
            draw_wrapper(tile_frame + 1, x, y, kind, item, lit, size);
            assert(tile_frame[0] == guard && tile_frame[length + 1] == guard);
            assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W,
                           (size_t)length * sizeof *full_frame));
        }
    }
    render_tile(0, 0);
}

static void check_box(int x, int y, int width, int height) {
    unsigned drawn = 0;
    for (int row = 0; row < 368; row++) for (int col = 0; col < 448; col++) {
        if (!pixels[row * 448 + col]) continue;
        assert(col >= x && col < x + width);
        assert(row >= y && row < y + height);
        drawn++;
    }
    assert(drawn > 0);
}

static void draw_page_asset(uint16_t *fb, int x, int y, int kind, int item) {
    ctx_t c = ctx_page(fb, TANK_W);
    if (kind == 0) page_stamp(&c, x, y, item, MSP_TEAL);
    else if (kind == 1) game_thumb(&c, x, y, item);
    else page_medal(&c, x, y, (unsigned)item);
}

static void check_page_asset(int kind, int item, int x, int y) {
    const uint16_t background = 0x1843, guard = 0xc59a;
    int count = TANK_W * TANK_H;
    int width = kind == 1 ? 40 : kind == 0 ? 24 : 20;
    int height = kind == 1 ? 32 : 24;
    for (int p = 0; p < count; p++) full_frame[p] = repeated[p] = background;
    render_tile(0, 0);
    draw_page_asset(full_frame, x, y, kind, item);
    draw_page_asset(repeated, x, y, kind, item);
    assert(!memcmp(full_frame, repeated, (size_t)count * sizeof *full_frame));
    int left = x * TANK_W / PAGE_W, top = y * TANK_H / PAGE_H;
    int right = (x + width - 1) * TANK_W / PAGE_W;
    int bottom = (y + height - 1) * TANK_H / PAGE_H;
    uint16_t colors[64]; int color_count = 0;
    for (int row = 0; row < TANK_H; row++) for (int col = 0; col < TANK_W; col++) {
        uint16_t pixel = full_frame[row * TANK_W + col];
        if (col < left || col > right || row < top || row > bottom) assert(pixel == background);
        else if (pixel != background) {
            int i = 0;
            while (i < color_count && colors[i] != pixel) i++;
            if (i == color_count) {
                assert(color_count < 64);
                colors[color_count++] = pixel;
            }
        }
    }
    if (x == 100 && y == 100) assert(color_count >= 4);
    for (int tile_height = 1; tile_height <= 17; tile_height += 16) {
        for (int row = 0; row < TANK_H; row += tile_height) {
            int height_now = TANK_H - row < tile_height ? TANK_H - row : tile_height;
            int length = TANK_W * height_now;
            tile_frame[0] = tile_frame[length + 1] = guard;
            for (int p = 1; p <= length; p++) tile_frame[p] = background;
            render_tile(row, height_now);
            draw_page_asset(tile_frame + 1, x, y, kind, item);
            assert(tile_frame[0] == guard && tile_frame[length + 1] == guard);
            assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W,
                           (size_t)length * sizeof *full_frame));
        }
    }
    render_tile(0, 0);
}

static void check_packed_urchin(void) {
    tank_t t; tank_init(&t, 42);
    t.sd_unlocks |= SD_ITEM_URCHIN;
    t.urchin_x = 100;
    t.urchin_frond = 0;
    ctx_t c = {pixels, 448, 1.0f, 0, 0, 448, 368, false};
    render_work_caches(true);
    {
        float speed = .8f;
        for (int pose = 0; pose < 16; pose++) {
            t.clock = pose * (TAU / 16) / speed;
            draw_urchin(&c, &t);
            assert(g_urchin_art);
            ur_pose_t p; urchin_pose(&p, t.clock, false);
            const uint8_t *art = g_urchin_art + pose * URCHIN_POSE_BYTES;
            for (int i = 0; i < 37 * 24; i++)
                assert(((art[i / 2] >> ((i & 1) * 4)) & 15) ==
                       urchin_tone(i % 37 - 18 + .5f, i / 37 - 16 + .5f, &p));
        }
    }
    assert(16 * URCHIN_POSE_BYTES == 7104);
    render_work_caches(false);
    assert(!g_urchin_art);
    memset(pixels, 0, sizeof pixels);
    puts("PASS: all 16 ornamental urchin poses preserve every tone including odd-row nibble boundaries; 7104-byte cache and release");
}
static void check_harbor_fish(void) {
    ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = .8f};
    for (int variety = 0; variety < FISH_VARIETY_COUNT; variety++)
        for (int stage = STAGE_FRY; stage <= STAGE_ELDER; stage++)
            for (int pose = 0; pose < 4; pose++) {
                fish_t f = help_tank.fish[0];
                f.variety = variety; f.stage = stage;
                f.x = TANK_W * .5f; f.y = TANK_H * .5f; f.size = .9f;
                f.yaw = f.yaw_tail = pose == 0 ? 1 : pose == 1 ? -1 : .15f;
                f.heading = pose == 3 ? -.6f : .4f;
                f.color = 0x72afa9; f.fin = 0xcb9b74; f.accent = 0xe9d8a2;
                f.pattern = PATTERN_TIGER; f.wearable = WEAR_NONE;
                memset(full_frame, 0x26, sizeof full_frame);
                draw_fish_core(&c, &f, 3.125f, false, f.size);
                if (variety == FISH_CLASSIC) {
                    float width = tank_fish_half_width(&f), top = tank_fish_top_clearance(&f);
                    float bottom = tank_fish_clearance(&f);
                    for (int y = 0; y < TANK_H; y++) for (int x = 0; x < TANK_W; x++) {
                        if (full_frame[y * TANK_W + x] == 0x2626) continue;
                        assert(x >= floorf(f.x - width) - 1 && x <= ceilf(f.x + width) + 1);
                        assert(y >= floorf(f.y - top) - 1 && y <= ceilf(f.y + bottom) + 1);
                    }
                }
                for (int row = 0; row < TANK_H; row += 7) {
                    int height = TANK_H - row < 7 ? TANK_H - row : 7;
                    int length = TANK_W * height;
                    memset(tile_frame, 0x26, sizeof tile_frame);
                    tile_frame[0] = tile_frame[length + 1] = 0xc59a;
                    ctx_t tile = c; tile.fb = tile_frame + 1; tile.oy = row; tile.h = height;
                    draw_fish_core(&tile, &f, 3.125f, false, f.size);
                    assert(tile_frame[0] == 0xc59a && tile_frame[length + 1] == 0xc59a);
                    assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W,
                                   (size_t)length * sizeof *full_frame));
                }
            }
    const char *const *frames[] = {SHRIMP_IDLE_A, SHRIMP_IDLE_B, SHRIMP_PECK, SHRIMP_DART};
    for (unsigned frame = 0; frame < sizeof frames / sizeof *frames; frame++)
        for (int y = 0; y < 8; y++) {
            assert(strlen(frames[frame][y]) == 18);
            for (int x = 0; x < 18; x++)
                assert(frames[frame][y][x] == '.' || strchr(SHRIMP_KEYS, frames[frame][y][x]));
        }
    printf("PASS: %dpx all species/stages/turns/pitches match guarded 7-row fish tiles; four segmented shrimp poses\n", TANK_W);
}

static void check_shark_web(const char *gallery) {
    ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
    for (int small = 0; small < 2; small++) for (int turn = -10; turn <= 10; turn++)
        for (int dive = -1; dive <= 1; dive++) {
            fish_t f = help_tank.fish[0];
            f.x = TANK_W / 2; f.y = TANK_H / 2; f.variety = FISH_SHARK;
            f.size = small ? .32f : 1; f.stage = small ? STAGE_FRY : STAGE_ADULT;
            f.yaw = turn / 10.0f; f.yaw_tail = -f.yaw;
            f.heading = dive * .7f; f.swim_phase = turn * .37f;
            fish_t before = f;
            fish_motion_t motion = fish_motion(&f);
            memset(full_frame, 0, sizeof full_frame);
            draw_shark_tail(&c, &f, &motion, 0xd8b37a);
            int painted = 0;
            for (int i = 0; i < TANK_W * TANK_H; i++) painted += full_frame[i] != 0;
            assert(painted >= (small ? 3 : 8));
            int solid_rows = 0;
            for (int y = 0; y < TANK_H; y++) {
                int first = TANK_W, last = -1;
                for (int x = 0; x < TANK_W; x++) if (full_frame[y * TANK_W + x]) {
                    if (first == TANK_W) first = x;
                    last = x;
                }
                for (int x = first; x <= last; x++) assert(full_frame[y * TANK_W + x]);
                solid_rows += last - first >= 1;
            }
            if (!small && abs(turn) >= 5) assert(solid_rows >= 2);
            for (int row = 0; row < TANK_H; row += 7) {
                int height = TANK_H - row < 7 ? TANK_H - row : 7, length = TANK_W * height;
                memset(tile_frame, 0, sizeof tile_frame);
                tile_frame[0] = tile_frame[length + 1] = 0xc59a;
                ctx_t tile = c; tile.fb = tile_frame + 1; tile.oy = row; tile.h = height;
                draw_shark_tail(&tile, &f, &motion, 0xd8b37a);
                assert(tile_frame[0] == 0xc59a && tile_frame[length + 1] == 0xc59a);
                assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W, (size_t)length * 2));
            }
            assert(!memcmp(&before, &f, sizeof f));
        }
    if (gallery) {
        for (int i = 0; i < TANK_W * TANK_H; i++) full_frame[i] = rgb565(0x10232b, 1);
        for (int pose = 0; pose < 12; pose++) {
            fish_t f = help_tank.fish[0];
            f.x = (pose % 4 + .5f) * TANK_W / 4;
            f.y = (pose / 4 + .5f) * TANK_H / 3;
            f.variety = FISH_SHARK; f.stage = pose >= 8 ? STAGE_FRY : STAGE_ADULT;
            f.size = pose >= 8 ? .36f : .68f; f.wearable = WEAR_NONE;
            f.yaw = pose % 4 == 0 ? 1 : pose % 4 == 1 ? -1 : pose % 4 == 2 ? .1f : -.1f;
            f.yaw_tail = pose >= 4 ? -f.yaw : f.yaw;
            f.heading = pose / 4 == 1 ? -.65f : .45f;
            draw_fish_core(&c, &f, 3.125f, false, 1);
        }
        capture_content_raw(gallery, "shark-turn-dive-fry");
        for (int i = 0; i < TANK_W * TANK_H; i++) full_frame[i] = rgb565(0x10232b, 1);
        for (int pose = 0; pose < 6; pose++) {
            fish_t f = help_tank.fish[0];
            f.x = (pose % 3 + .5f) * TANK_W / 3;
            f.y = (pose / 3 + .5f) * TANK_H / 2;
            f.variety = FISH_SHARK; f.stage = STAGE_ADULT; f.size = .83f;
            f.wearable = WEAR_NONE; f.fin = 0x7dafa9; f.color = 0x738fa0;
            f.yaw = f.yaw_tail = pose % 3 == 1 ? -1 : 1;
            f.heading = pose % 3 == 0 ? 0 : pose % 3 == 1 ? -.45f : .45f;
            f.swim_phase = pose < 3 ? 0 : 2;
            if (pose < 3) draw_fish_core(&c, &f, 3.125f, false, 1);
            else {
                fish_motion_t motion = fish_motion(&f);
                draw_shark_tail(&c, &f, &motion, f.fin);
            }
            const char *label = pose % 3 == 0 ? "LEVEL RIGHT" : pose % 3 == 1 ? "CLIMB LEFT" : "DIVE RIGHT";
            draw_text(&c, (int)f.x - text_w(label, 1) / 2, (int)f.y + 32, 1, 0xf0d4a0, label);
        }
        capture_content_raw(gallery, "shark-side-on-tail-isolated");
    }
    printf("PASS: %dpx shark web stays filled through 126 opposing-yaw turn/dive/fry poses; guarded tiles and no mutation\n", TANK_W);
}

static void draw_live_creature_fixture(ctx_t *c, const tank_t *t) {
    src_t palette[SHRIMP_TONES];
    for (int i = 0; i < SHRIMP_TONES; i++) palette[i] = src_color(SHRIMP_RGB[i], c->dim);
    for (int i = 0; i < t->shrimp_n; i++) draw_shrimp(c, &t->shrimp[i], palette);
    draw_snail(c, t, tank_snail_upright(t));
    draw_urchin(c, t); draw_seahorse(c, t);
}

static void check_live_creature_art(const char *gallery) {
    tank_t t; tank_init(&t, 542);
    t.n_fish = 0; t.sd_unlocks = SD_ITEM_SNAIL | SD_ITEM_SHRIMP | SD_ITEM_URCHIN | SD_ITEM_SEAHORSE;
    t.snail_x = TANK_W / 4; t.urchin_x = TANK_W * .72f;
    t.sh_x = TANK_W * .72f; t.sh_y = TANK_H * .48f; t.sh_hidden = false;
    t.shrimp_n = 3;
    for (int pose = 0; pose < 4; pose++) {
        t.clock = 1.25f + pose * .43f;
        t.snail_y = pose & 1 ? TANK_H * .45f : SNAIL_FLOOR_Y;
        t.snail_heading = pose * TAU / 4;
        t.sh_facing = pose & 1 ? -1 : 1; t.sh_mode = SH_DRIFT;
        t.sh_vx = pose & 1 ? 30 : 0; t.sh_vy = pose & 1 ? -10 : 0;
        t.sh_land = 0; t.sh_akind = SH_ANCHOR_NONE;
        for (int i = 0; i < 3; i++) {
            shrimp_t *q = &t.shrimp[i];
            q->x = TANK_W * .2f + i * 22; q->y = TANK_H * .22f;
            q->yaw = i == 1 ? -1 : 1; q->ph = t.clock;
            q->dart = pose == 3; q->pecking = pose == 2;
        }
        tank_t before = t;
        ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
        for (int i = 0; i < TANK_W * TANK_H; i++) full_frame[i] = rgb565(0x10232b, 1);
        draw_live_creature_fixture(&c, &t);
        for (int row = 0; row < TANK_H; row += 7) {
            int height = TANK_H - row < 7 ? TANK_H - row : 7, length = TANK_W * height;
            for (int i = 0; i < length + 2; i++) tile_frame[i] = rgb565(0x10232b, 1);
            tile_frame[0] = tile_frame[length + 1] = 0xc59a;
            ctx_t tile = c; tile.fb = tile_frame + 1; tile.oy = row; tile.h = height;
            draw_live_creature_fixture(&tile, &t);
            assert(tile_frame[0] == 0xc59a && tile_frame[length + 1] == 0xc59a);
            assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W, (size_t)length * 2));
        }
        assert(!memcmp(&before, &t, sizeof t));
        if (gallery) {
            char name[48]; snprintf(name, sizeof name, "live-creatures-pose-%d", pose);
            capture_content_raw(gallery, name);
        }
    }
    puts("PASS: live shrimp/snail floor/urchin/seahorse cruise fixtures have exact guarded 7-row pixels and no state mutation");
}

static void check_instrument_themes(const char *gallery) {
    tank_t t; tank_init(&t, 542);
    t.n_fish = 0; t.tool = TOOL_HAND; t.clock_requested = false;
    t.progression.theme_unlocks = (1u << JOURNAL_THEME_COUNT) - 1;
    t.aquariums.clock_theme = CLOCK_OFF;
    render_tile(0, 0); render_region(0, 0); render_work_caches(true);
    uint32_t theme_hashes[JOURNAL_THEME_COUNT];
    for (int theme = 0; theme < JOURNAL_THEME_COUNT; theme++) {
        t.journal.theme = (uint8_t)theme;
        tank_t before = t;
        render_tank(&t, full_frame, TANK_W);
        theme_hashes[theme] = 0;
        for (int i = 0; i < TANK_W * TANK_H; i++) theme_hashes[theme] = theme_hashes[theme] * 33u + full_frame[i];
        for (int previous = 0; previous < theme; previous++) assert(theme_hashes[theme] != theme_hashes[previous]);
        memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * 2);
        for (int row = 0; row < TANK_H; row += 7) {
            int height = TANK_H - row < 7 ? TANK_H - row : 7, length = TANK_W * height;
            tile_frame[0] = tile_frame[length + 1] = 0xc59a;
            render_tile(row, height); render_tank(&t, tile_frame + 1, TANK_W);
            assert(tile_frame[0] == 0xc59a && tile_frame[length + 1] == 0xc59a);
            assert(!memcmp(tile_frame + 1, repeated + row * TANK_W, (size_t)length * 2));
        }
        render_tile(0, 0);
        assert(!memcmp(&before, &t, sizeof t));
        if (gallery) {
            memcpy(full_frame, repeated, (size_t)TANK_W * TANK_H * 2);
            char name[40]; snprintf(name, sizeof name, "crafted-theme-%d", theme);
            capture_content_raw(gallery, name);
        }
    }
    for (int theme = CLOCK_OFF + 1; theme < CLOCK_THEME_COUNT; theme++) {
        t.aquariums.clock_theme = (uint8_t)theme;
        t.aquariums.clock_layout = clock_layout_set_size(0, CLOCK_LARGE);
        for (int i = 0; i < TANK_W * TANK_H; i++) full_frame[i] = rgb565(0x10232b, 1);
        render_clock_overlay(&t, full_frame, TANK_W, INT64_C(1792803600));
        if (gallery) {
            char name[40]; snprintf(name, sizeof name, "crafted-clock-%d", theme);
            capture_content_raw(gallery, name);
        }
    }
    for (int i = 0; i < TANK_W * TANK_H; i++) full_frame[i] = rgb565(0x10232b, 1);
    ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
    uint32_t hashes[3];
    for (unsigned tier = 0; tier < 3; tier++) {
        memset(repeated, 0, sizeof repeated);
        ctx_t pellet = c; pellet.fb = repeated;
        draw_food_tier(&pellet, 10, 10, tier, 0);
        hashes[tier] = 0;
        for (int i = 0; i < TANK_W * TANK_H; i++) hashes[tier] = hashes[tier] * 33u + repeated[i];
        draw_food_tier(&c, 30 + tier * 70, 40, tier, 0);
    }
    assert(hashes[0] != hashes[1] && hashes[1] != hashes[2] && hashes[0] != hashes[2]);
    if (gallery) capture_content_raw(gallery, "food-tiers");
    puts("PASS: eight crafted themes have guarded tiled pixels/no mutation; all three live pellet tiers have distinct pixels");
}

static void check_serene_interface(const char *gallery) {
    size_t bytes = (size_t)TANK_W * TANK_H * sizeof *full_frame;
    assert(48 + render_text_w("FULLNESS", 1) < 149);
    render_tile(0, 0); render_region(0, 0);
    ctx_t c = ctx_page(full_frame, TANK_W);
    page_backdrop(&c, 0, 0, PAGE_W, PAGE_H);
    for (int x = 196; x < 252; x++)
        assert(full_frame[(int)render_frame_y(358) * TANK_W + (int)render_frame_x((float)x)] != rgb565(0x577570, 1));
    uint32_t hashes[COMPANION_EMBLEM_COUNT];
    for (unsigned emblem = 0; emblem < COMPANION_EMBLEM_COUNT; emblem++) {
        memset(full_frame, 0, bytes);
        render_tank_emblem(full_frame, TANK_W, 100, 100, emblem);
        uint16_t colors[64]; int count = 0, painted = 0;
        hashes[emblem] = 0;
        for (int i = 0; i < TANK_W * TANK_H; i++) {
            uint16_t pixel = full_frame[i];
            hashes[emblem] = hashes[emblem] * 33u + pixel;
            if (!pixel) continue;
            painted++;
            int j = 0; while (j < count && colors[j] != pixel) j++;
            if (j == count && count < 64) colors[count++] = pixel;
        }
        if (painted < 20 || count < 4) fprintf(stderr, "emblem %u: %d pixels, %d colors\n", emblem, painted, count);
        assert(painted >= 20 && count >= 4);
        for (unsigned prior = 0; prior < emblem; prior++) assert(hashes[emblem] != hashes[prior]);
        memcpy(repeated, full_frame, bytes);
        for (int y = 0; y < TANK_H; y++) {
            render_tile(y, 1);
            memset(tile_frame, 0, sizeof tile_frame);
            render_tank_emblem(tile_frame + 1, TANK_W, 100, 100, emblem);
            assert(!memcmp(tile_frame + 1, repeated + y * TANK_W, TANK_W * sizeof *repeated));
        }
        render_tile(0, 0);
    }
    static const uint32_t flake_colors[] = {0xef725f, 0xecc65a, 0x65b887, 0x71b9ce, 0xc98cbc};
    ctx_t food = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
    for (unsigned variant = 0; variant < 5; variant++) {
        memset(full_frame, 0, bytes);
        draw_food_tier(&food, 30, 30, PROGRESSION_FOOD_PLUS, variant);
        bool found = false;
        for (int i = 0; i < TANK_W * TANK_H; i++) found |= full_frame[i] == rgb565(flake_colors[variant], 1);
        assert(found);
    }
    tank_t t; tank_init(&t, 542); tank_new_population(&t);
    for (unsigned kind = 0; kind < 4; kind++) for (int level = 0; level <= 10; level++) {
        memset(full_frame, 0, bytes);
        render_fish_meter(full_frame, TANK_W, 100, kind, level);
        if (!kind && level == 10) {
            uint16_t lit = rgb565(0xe4b96c, 1);
            int runs = 0, row = (int)render_frame_y(114);
            bool previous = false;
            for (int x = (int)render_frame_x(149); x < (int)render_frame_x(364); x++) {
                bool on = full_frame[row * TANK_W + x] == lit;
                if (on && !previous) runs++;
                previous = on;
            }
            assert(runs == 10);
        }
        memcpy(repeated, full_frame, bytes);
        for (int y = 0; y < TANK_H; y++) {
            render_tile(y, 1);
            memset(tile_frame, 0, sizeof tile_frame);
            render_fish_meter(tile_frame + 1, TANK_W, 100, kind, level);
            assert(!memcmp(tile_frame + 1, repeated + y * TANK_W, TANK_W * sizeof *repeated));
        }
        render_tile(0, 0);
    }
    companion_open_section(COMPANION_SECTION_SUMMARY);
    companion_render(&t, full_frame, TANK_W);
    if (gallery) capture_content_raw(gallery, "serene-fish-summary");
    companion_open_section(COMPANION_SECTION_IDENTITY);
    companion_render(&t, full_frame, TANK_W);
    if (gallery) capture_content_raw(gallery, "serene-tank-identity");
    page_backdrop(&c, 0, 0, PAGE_W, PAGE_H);
    for (unsigned i = 0; i < COMPANION_EMBLEM_COUNT; i++) {
        int ex = 30 + (int)(i % 6) * 72, ey = 70 + (int)(i / 6) * 70;
        render_tank_emblem(full_frame, TANK_W, ex, ey, i);
        render_text(full_frame, TANK_W, ex, ey + 32, 1, 0xe7d8bb, companion_emblem(i));
    }
    for (unsigned i = 0; i < 3; i++)
        render_food_sample(full_frame, TANK_W, 100 + (int)i * 110, 250, i);
    if (gallery) capture_content_raw(gallery, "serene-emblems-food");
    puts("PASS: no decorative page dots; twelve distinct multicolor emblems; five stable rainbow flakes; all 44 meter levels match one-row clipping");
}

static void check_harbor_scene(const char *gallery) {
    tank_t t; tank_init(&t, 542); tank_new_population(&t);
    t.sd_unlocks |= SD_ITEM_CASTLE | SD_ITEM_CORAL | SD_ITEM_CLUSTER | SD_ITEM_PLANT |
                    SD_ITEM_SNAIL | SD_ITEM_SHRIMP | SD_ITEM_URCHIN | SD_ITEM_SEAHORSE;
    t.snail_x = TANK_W * .2f; t.snail_y = SNAIL_FLOOR_Y;
    t.urchin_x = TANK_W * .75f;
    t.sh_x = TANK_W * .85f; t.sh_y = TANK_H * .5f; t.sh_hidden = false;
    t.shrimp_n = 3;
    for (int i = 0; i < t.shrimp_n; i++) {
        t.shrimp[i].x = TANK_W * .2f + i * 18;
        t.shrimp[i].y = TANK_H * .8f;
        t.shrimp[i].yaw = 1;
    }
    t.clock_requested = false; t.aquariums.clock_theme = CLOCK_OFF;
    t.tool = TOOL_HAND; t.clock = 3.125f;
    tank_t snapshot = t;
    size_t bytes = (size_t)TANK_W * TANK_H * sizeof *full_frame;
    for (int cached = 0; cached < 2; cached++) {
        render_work_caches(cached != 0);
        for (int night = 0; night < 2; night++) {
            t.night = night != 0;
            render_tile(0, 0); render_region(0, 0);
            render_tank(&t, full_frame, TANK_W);
            memcpy(repeated, full_frame, bytes);
            for (int row = 0; row < TANK_H; row += 40) {
                int height = TANK_H - row < 40 ? TANK_H - row : 40;
                int length = TANK_W * height;
                memset(tile_frame, 0, sizeof tile_frame);
                tile_frame[0] = tile_frame[length + 1] = 0xc59a;
                render_tile(row, height);
                render_tank(&t, tile_frame + 1, TANK_W);
                assert(tile_frame[0] == 0xc59a && tile_frame[length + 1] == 0xc59a);
                assert(!memcmp(tile_frame + 1, repeated + row * TANK_W,
                               (size_t)length * sizeof *full_frame));
            }
            render_tile(0, 0);
            if (gallery && cached) {
                memcpy(full_frame, repeated, bytes);
                capture_content_raw(gallery, night ? "harbor-night" : "harbor-scene");
            }
        }
    }
    t.night = snapshot.night;
    assert(!memcmp(&t, &snapshot, sizeof t));
    render_work_caches(true);
    render_tile(0, 0);
    const int draws = 200;
    clock_t start = clock();
    for (int i = 0; i < draws; i++) render_tank(&t, full_frame, TANK_W);
    printf("HOST ART %dx%d: %.3fms full uncached-background scene, helpers+castle+coral+cluster+sword; work caches %zu bytes\n",
           TANK_W, TANK_H, (double)(clock() - start) * 1000 / CLOCKS_PER_SEC / draws,
           render_work_cache_bytes());
    printf("PASS: %dpx day/night live+work-cache scenes match guarded 40-row tiles; render leaves tank unchanged\n", TANK_W);
}

static void check_harbor_helpers(const char *gallery) {
    static const char *names[] = {"SHRIMP", "NERITE", "URCHIN", "SEAHORSE"};
    ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
    uint16_t background = rgb565(0x102b34, 1);
    for (int i = 0; i < TANK_W * TANK_H; i++) full_frame[i] = background;
    for (int creature = CREATURE_SHRIMP; creature <= CREATURE_SEAHORSE; creature++) {
        float x = TANK_W * (creature % 2 ? .75f : .25f);
        float y = TANK_H * (creature / 2 ? .70f : .25f);
        draw_creature_portrait(&c, x, y, creature == CREATURE_SHRIMP ? 3 : 2, creature, 0, 3.125f);
    }
    for (int row = 0; row < TANK_H; row += 7) {
        int height = TANK_H - row < 7 ? TANK_H - row : 7, length = TANK_W * height;
        for (int i = 1; i <= length; i++) tile_frame[i] = background;
        tile_frame[0] = tile_frame[length + 1] = 0xc59a;
        ctx_t tile = c; tile.fb = tile_frame + 1; tile.oy = row; tile.h = height;
        for (int creature = CREATURE_SHRIMP; creature <= CREATURE_SEAHORSE; creature++) {
            float x = TANK_W * (creature % 2 ? .75f : .25f);
            float y = TANK_H * (creature / 2 ? .70f : .25f);
            draw_creature_portrait(&tile, x, y, creature == CREATURE_SHRIMP ? 3 : 2, creature, 0, 3.125f);
        }
        assert(tile_frame[0] == 0xc59a && tile_frame[length + 1] == 0xc59a);
        assert(!memcmp(tile_frame + 1, full_frame + row * TANK_W,
                       (size_t)length * sizeof *full_frame));
    }
    if (gallery) {
        for (int creature = 0; creature < 4; creature++) {
            int x = (int)(TANK_W * (creature % 2 ? .75f : .25f));
            int y = (int)(TANK_H * (creature / 2 ? .70f : .25f)) + (creature / 2 ? 42 : 28);
            draw_text(&c, x - text_w(names[creature], 1) / 2, y, 1, 0xc5d5c7, names[creature]);
        }
        capture_content_raw(gallery, "harbor-helpers");
    }
    printf("PASS: %dpx helper portraits match guarded 7-row tiles\n", TANK_W);
}

static void check_harbor_castle(void) {
    render_tile(0, 0); render_region(0, 0);
    g_npc = 0;
    ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
    cst_t k = {.c = &c, .cx = TANK_W / 2, .layer = 0, .final = false};
    castle_tint_fill(c.dim);
    render_work_caches(false);
    memset(full_frame, 0x26, sizeof full_frame);
    castle_front_row(&k);
    memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame);
    render_work_caches(true);
    memset(full_frame, 0x26, sizeof full_frame);
    castle_front_cached(&k);
    assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * sizeof *full_frame));
    assert(full_frame[(CASTLE_FY - 5) * TANK_W + k.cx] == 0x2626);
    assert(g_castle_art);
    printf("PASS: %dpx harbor gatehouse live/packed pixels identical; gateway remains transparent\n", TANK_W);
}

static void check_starter_refuge(const char *gallery) {
    tank_t t; tank_init(&t, 542);
    t.n_fish = 0; t.sd_unlocks = 0;
    t.tool = TOOL_HAND; t.clock_requested = false;
    t.aquariums.clock_theme = CLOCK_OFF;
    render_tile(0, 0); render_region(0, 0);
    render_set_scene_cache(NULL); render_set_dirty_mask(NULL);
    uint16_t *backdrop = malloc(12000);
    assert(backdrop);
    for (int detail = SCENE_BALANCED; detail <= SCENE_SIMPLE; detail++) {
        render_device_t device = {0, 0, false, -1, (uint8_t)detail};
        render_set_device(&device);
        for (int move = 0; move < 2; move++) {
            if (move) memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame);
            t.reef_x = TANK_W * (move ? .6f : .2f);
            if (move) {
                render_tank(&t, full_frame, TANK_W);
                assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * sizeof *full_frame));
                memcpy(tile_frame, full_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame);
            }
            render_set_backdrop_cache(NULL, 0);
            render_tank(&t, full_frame, TANK_W);
            if (move) assert(!memcmp(full_frame, tile_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame));
            memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame);
            render_set_backdrop_cache(backdrop, 12000);
            render_tank(&t, full_frame, TANK_W);
            assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * sizeof *full_frame));
            for (int row = 0; row < TANK_H; row += 7) {
                int height = TANK_H - row < 7 ? TANK_H - row : 7, length = TANK_W * height;
                tile_frame[0] = tile_frame[length + 1] = 0xc59a;
                render_tile(row, height);
                render_tank(&t, tile_frame + 1, TANK_W);
                assert(tile_frame[0] == 0xc59a && tile_frame[length + 1] == 0xc59a);
                assert(!memcmp(tile_frame + 1, repeated + row * TANK_W,
                               (size_t)length * sizeof *full_frame));
            }
            render_tile(0, 0);
            if (gallery && !move && detail == SCENE_BALANCED)
                capture_content_raw(gallery, "open-sand-nursery");
        }
    }
    render_set_backdrop_cache(NULL, 0); free(backdrop);
    render_device_t device = {0, 0, false, -1, SCENE_BALANCED};
    render_set_device(&device);
    uint16_t *scene = malloc((size_t)TANK_W * TANK_H * sizeof *scene);
    uint32_t *dirty = calloc(RENDER_DIRTY_WORDS, sizeof *dirty);
    assert(scene && dirty);
    render_set_scene_cache(scene); render_set_dirty_mask(dirty);
    t.reef_x = TANK_W * .2f;
    render_tank(&t, full_frame, TANK_W);
    t.reef_x = TANK_W * .6f;
    render_tank(&t, full_frame, TANK_W);
    memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame);
    render_set_scene_cache(NULL); render_set_scene_cache(scene);
    render_tank(&t, full_frame, TANK_W);
    assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * sizeof *full_frame));
    render_set_scene_cache(NULL); render_set_dirty_mask(NULL);
    free(scene); free(dirty);
    t.sd_unlocks = SD_ITEM_PLANT;
    t.reef_x = TANK_W * .2f;
    render_tank(&t, full_frame, TANK_W);
    if (gallery) capture_content_raw(gallery, "sword-refuge");
    render_work_caches(false); render_work_caches(true);
    ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
    memset(full_frame, 0, sizeof full_frame);
    g_veg_mask_cx = -1; g_veg_arch_pass = 0; g_veg_skip = 0;
    draw_veg(&c, &t, 3, VEG_SEED[3], -1, false);
    uint16_t colors[16]; int count = 0;
    for (int i = 0; i < TANK_W * TANK_H; i++) if (full_frame[i]) {
        int j = 0; while (j < count && colors[j] != full_frame[i]) j++;
        if (j == count && count < 16) colors[count++] = full_frame[i];
    }
    assert(count >= 5);
    clock_t start = clock();
    for (int i = 0; i < 500; i++) draw_veg(&c, &t, 3, VEG_SEED[3], -1, false);
    printf("HOST SWORD %dx%d: %.3fms authored veins/crown; no new cache bank\n",
           TANK_W, TANK_H, (double)(clock() - start) * 1000 / CLOCKS_PER_SEC / 500);
    t.sd_unlocks |= SD_ITEM_CASTLE | SD_ITEM_CORAL | SD_ITEM_CLUSTER |
                    (UINT64_C(1) << 10) | (UINT64_C(1) << 19);
    render_tank(&t, full_frame, TANK_W);
    for (int k = 0; k < g_npc; k++) {
        piece_t *piece = &g_pc[k];
        bool mirrored = piece->mirror;
        const int widths[] = {1, 21, 32};
        for (int flip = 0; flip < 2; flip++) {
            piece->mirror = flip != 0;
            for (size_t w = 0; w < sizeof widths / sizeof widths[0]; w++)
                for (int y = piece->y0 - 1; y <= piece->y0 + piece->rows; y += 3)
                    for (int x = piece->x0 - 33; x < piece->x0 + piece->w + 33; x += 3) {
                        uint32_t expected = 0;
                        for (int i = 0; i < widths[w]; i++)
                            if (pc_covers(k, x + i, y)) expected |= 1u << i;
                        assert(pc_row_bits(k, x, widths[w], y) == expected);
                    }
        }
        piece->mirror = mirrored;
    }
    for (int pass = -1; pass <= 1; pass++) for (int subset = 0; subset < 2; subset++) {
        g_veg_arch_pass = pass;
        g_veg_mask_cx = TANK_W / 2;
        g_veg_skip = subset ? UINT64_C(0xaaaaaaaaaaaaaaaa) : UINT64_MAX;
        for (int y = 0; y < TANK_H; y += 7) for (int x = -10; x < TANK_W + 10; x += 13) {
            uint32_t expected = 0;
            for (int i = 0; i < 21; i++) {
                bool blocked = pass < 0 ? !castle_arch(x + i, y) :
                               pass > 0 && castle_arch(x + i, y);
                for (int k = 0; k < g_npc && !blocked; k++)
                    if (((g_veg_skip >> k) & 1) && pc_covers(k, x + i, y)) blocked = true;
                if (blocked) expected |= 1u << i;
            }
            assert(veg_row_mask(x, x + 20, y) == expected);
        }
    }
    g_veg_arch_pass = 0; g_veg_mask_cx = -1; g_veg_skip = 0;
    puts("PASS: shared sword row masks match scalar piece/arch visibility, both passes, subsets and offscreen edges");
    printf("PASS: %dpx reserved reef anchor paints no structure; live/backdrop7-row pixels match at two positions and scene details\n", TANK_W);
}

static void check_creature_pairs(const char *gallery) {
    tank_t t; tank_init(&t, 542);
    t.n_fish = 0;
    t.sd_unlocks = SD_ITEM_SNAIL | SD_ITEM_URCHIN | SD_ITEM_SEAHORSE;
    t.tool = TOOL_HAND; t.clock_requested = false;
    t.aquariums.clock_theme = CLOCK_OFF;
    t.snail_x = TANK_W * .24f; t.snail_y = SNAIL_FLOOR_Y;
    t.urchin_x = TANK_W * .7f;
    t.sh_x = TANK_W * .5f; t.sh_y = TANK_H * .48f; t.sh_hidden = false;
    t.clock = 3.125f;
    t.creatures.version = 1;
    for (int stock = 0; stock < CREATURE_STOCK_COUNT; stock++) t.creatures.stock[stock].adults = 1;
    for (int adults = 1; adults <= 2; adults++) {
        for (int stock = 0; stock < CREATURE_STOCK_COUNT; stock++) t.creatures.stock[stock].adults = adults;
        for (int creature = CREATURE_SNAIL; creature <= CREATURE_SEAHORSE; creature++) {
            float x, y;
            assert(tank_creature_partner_pose(&t, creature, &x, &y) == (adults == 2));
            if (adults == 2) {
                assert(x >= 20 && x <= TANK_W - 20 && y >= 20 && y <= TANK_H - 10);
                assert(creature == CREATURE_SNAIL ? tank_snail_hit(&t, x, y) :
                       creature == CREATURE_URCHIN ? tank_urchin_hit(&t, x, y) : tank_seahorse_hit(&t, x, y));
            }
            memset(full_frame, 0x26, sizeof full_frame);
            ctx_t c = {.fb = full_frame, .stride = TANK_W, .w = TANK_W, .h = TANK_H, .dim = 1};
            draw_creature_partner(&c, &t, creature);
            int painted = 0;
            for (int i = 0; i < TANK_W * TANK_H; i++) painted += full_frame[i] != 0x2626;
            assert(adults == 1 ? painted == 0 : painted > 30);
        }
        float x, y;
        assert(!tank_creature_partner_pose(&t, CREATURE_SHRIMP, &x, &y));
        assert(!tank_creature_partner_pose(&t, CREATURE_MUSSEL, &x, &y));
        for (int front = 0; front < 2; front++) {
            t.snail_front = t.sh_front = front != 0;
            render_tile(0, 0); render_region(0, 0);
            render_tank(&t, full_frame, TANK_W);
            memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame);
            for (int row = 0; row < TANK_H; row += 7) {
                int height = TANK_H - row < 7 ? TANK_H - row : 7, length = TANK_W * height;
                tile_frame[0] = tile_frame[length + 1] = 0xc59a;
                render_tile(row, height);
                render_tank(&t, tile_frame + 1, TANK_W);
                assert(tile_frame[0] == 0xc59a && tile_frame[length + 1] == 0xc59a);
                assert(!memcmp(tile_frame + 1, repeated + row * TANK_W,
                               (size_t)length * sizeof *full_frame));
            }
            render_tile(0, 0);
            if (gallery && !front) capture_content_raw(gallery, adults == 2 ? "creature-pairs" : "creature-singles");
        }
    }
    clock_t start = clock();
    for (int stock = 0; stock < CREATURE_STOCK_COUNT; stock++) t.creatures.stock[stock].adults = 1;
    for (int i = 0; i < 500; i++) render_tank(&t, full_frame, TANK_W);
    double singles_ms = (double)(clock() - start) * 1000 / CLOCKS_PER_SEC / 500;
    for (int stock = 0; stock < CREATURE_STOCK_COUNT; stock++) t.creatures.stock[stock].adults = 2;
    start = clock();
    for (int i = 0; i < 500; i++) render_tank(&t, full_frame, TANK_W);
    printf("HOST PAIRS %dx%d: singles %.3fms / pairs %.3fms three bounded second adults; no new state/cache allocation\n",
           TANK_W, TANK_H, singles_ms, (double)(clock() - start) * 1000 / CLOCKS_PER_SEC / 500);
    uint16_t *scene = malloc((size_t)TANK_W * TANK_H * sizeof *scene);
    uint32_t *dirty = calloc(RENDER_DIRTY_WORDS, sizeof *dirty);
    assert(scene && dirty);
    render_set_scene_cache(scene); render_set_dirty_mask(dirty);
    render_tank(&t, full_frame, TANK_W);
    for (int adults = 2; adults >= 0; adults--) {
        for (int stock = 0; stock < CREATURE_STOCK_COUNT; stock++) t.creatures.stock[stock].adults = adults;
        if (!adults) t.sd_unlocks = 0;
        t.snail_x += 3; t.urchin_x -= 4; t.sh_x += 2;
        render_tank(&t, full_frame, TANK_W);
        memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame);
        render_set_scene_cache(NULL); render_set_scene_cache(scene);
        render_tank(&t, full_frame, TANK_W);
        assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * sizeof *full_frame));
    }
    render_set_scene_cache(NULL); render_set_dirty_mask(NULL);
    free(scene); free(dirty);
    printf("PASS: %dpx one adult never paints a partner; actual pairs have shared hit geometry and exact foreground/backlane7-row pixels\n", TANK_W);
}

int main(int argc, char **argv) {
    assert(argc >= 2 && argc <= 4);
    if (getenv("POCKET_TANK_DUMP_GRIPS") && !strcmp(getenv("POCKET_TANK_DUMP_GRIPS"), "1")) {
        for (int item = 9; item < SD_ITEM_COUNT; item++) {
            if (item == 13 || tank_decor_surface(item) || !tank_decor_movable(item)) continue;
            uint8_t x[3] = {0}, y[3] = {0}, hw[3] = {0};
            int n = source_ornament_grips(item, x, y, hw);
            printf("    [%d] = {%d, {%u,%u,%u}, {%u,%u,%u}, {%u,%u,%u}},\n",
                   item, n, x[0], x[1], x[2], y[0], y[1], y[2], hw[0], hw[1], hw[2]);
        }
        return 0;
    }
    const char *gallery = argc > 2 && strcmp(argv[2], "-") ? argv[2] : NULL;
    const char *content_gallery = argc > 3 ? argv[3] : NULL;
    FILE *icons = fopen(argv[1], "rb");
    assert(icons);
    icon_bank_bytes = fread(icon_bank, 1, sizeof icon_bank, icons);
    assert(!ferror(icons) && feof(icons));
    assert(!fclose(icons));
    if (getenv("POCKET_TANK_HARBOR_ART") && !strcmp(getenv("POCKET_TANK_HARBOR_ART"), "1")) {
        tank_init(&help_tank, 542); tank_new_population(&help_tank);
        for (int resolution = 0; resolution < 2; resolution++) {
            tank_resolution(resolution != 0);
            check_packed_urchin();
            check_fish_material();
            check_harbor_fish();
            check_serene_interface(gallery);
            check_shark_web(gallery);
            check_live_creature_art(gallery);
            check_harbor_castle();
            check_harbor_scene(gallery);
            check_harbor_helpers(gallery);
            check_starter_refuge(gallery);
            check_creature_pairs(gallery);
            check_instrument_themes(gallery);
            check_font_clock_cache();
            check_clock_replay_pixels();
            if (gallery) capture_fish_materials(gallery);
        }
        render_work_caches(false);
        return 0;
    }
    check_packed_urchin();
    ctx_t c = {pixels, 448, 1.0f, 0, 0, 448, 368, false};
    check_puzzle_games();
    check_puzzle_rewards();
    check_runner_and_architect();
    uint32_t previews[18];
    for (int game = 0; game < 18; game++) {
        memset(pixels, 0, sizeof pixels);
        game_thumb(&c, 100, 100, game);
        check_box(100, 100, 40, 32);
        uint32_t hash = 2166136261u;
        for (int row = 100; row < 132; row++) for (int col = 100; col < 140; col++)
            hash = (hash ^ pixels[row * 448 + col]) * 16777619u;
        for (int previous = 0; previous < game; previous++) assert(hash != previews[previous]);
        previews[game] = hash;
        assert(draw_text_wrap(&c, 100, 100, 136, 0xffffff, game_names[game]) <= 2);
        assert(24 + text_w(game_titles[game], 1) < 164);
    }
    uint32_t stamps[STAMP_CLEAN + 1];
    for (int stamp = STAMP_FISH; stamp <= STAMP_CLEAN; stamp++) {
        memset(pixels, 0, sizeof pixels);
        page_stamp(&c, 100, 100, stamp, MSP_TEAL);
        check_box(100, 100, 24, 24);
        uint32_t hash = 2166136261u;
        for (int row = 100; row < 124; row++) for (int col = 100; col < 124; col++)
            hash = (hash ^ pixels[row * 448 + col]) * 16777619u;
        for (int previous = 0; previous < stamp; previous++) assert(hash != stamps[previous]);
        stamps[stamp] = hash;
        memset(pixels, 0, sizeof pixels);
        page_stamp(&c, 100, 100, stamp, MSP_DIM);
        const uint16_t dim = rgb565(MSP_DIM, 1);
        for (int row = 100; row < 124; row++) for (int col = 100; col < 124; col++) {
            uint16_t pixel = pixels[row * 448 + col];
            assert((pixel >> 11) <= (dim >> 11));
            assert(((pixel >> 5) & 63) <= ((dim >> 5) & 63));
            assert((pixel & 31) <= (dim & 31));
        }
    }
    uint32_t theme_hashes[JOURNAL_THEME_COUNT];
    for (int theme = 0; theme < JOURNAL_THEME_COUNT; theme++) {
        for (int unlocked = 0; unlocked < 2; unlocked++) {
            memset(pixels, 0, sizeof pixels);
            page_theme_thumb(&c, 100, 100, theme, unlocked != 0);
            check_box(100, 100, 46, 28);
            if (!unlocked) continue;
            uint16_t colors[32]; int count = 0; uint32_t hash = 2166136261u;
            for (int row = 100; row < 128; row++) for (int col = 100; col < 146; col++) {
                uint16_t pixel = pixels[row * 448 + col];
                hash = (hash ^ pixel) * 16777619u;
                int j = 0; while (j < count && colors[j] != pixel) j++;
                if (j == count && count < 32) colors[count++] = pixel;
            }
            assert(count >= 10);                 /* a diorama, not a flat glyph */
            for (int prior = 0; prior < theme; prior++) assert(theme_hashes[prior] != hash);
            theme_hashes[theme] = hash;
        }
    }
    for (unsigned medal = 0; medal < 5; medal++) {
        memset(pixels, 0, sizeof pixels);
        page_medal(&c, 100, 100, medal);
        check_box(100, 100, 20, 24);
    }
    for (int goal = 0; goal < JOURNAL_GOAL_N; goal++) {
        const journal_goal_t *g = &JOURNAL_GOALS[goal];
        assert(text_w(g->name, 2) <= 338);
        assert(text_w(g->detail, 1) <= 360);
        char reward[64];
        snprintf(reward, sizeof reward, "%u/%u +%uXP +%uC", g->target, g->target, g->xp, g->coins);
        assert(64 + text_w(reward, 1) < 348); /* CLAIM column stays separate. */
    }
    check_tank_materials();
    for (int resolution = 0; resolution < 2; resolution++) {
        tank_resolution(resolution != 0);
        check_boot_logo(gallery);
        check_fish_material();
        check_font_coverage();
        check_font_clock_cache();
        check_clock_replay_pixels();
        check_ornament_spans();
        check_companion_navigation();
        check_casino();
        check_casino_story_art(gallery);
        check_ground_cover();
        check_serene_interface(gallery);
        check_kelp_forest();
        check_kelp();
        check_decor_perches();
        check_retired_lantern();
        check_content_page_tiles();
        check_inventory_ui();
        assert(TANK_W == (resolution ? 320 : 240));
        check_menu_layout(gallery);
        benchmark_modern_surfaces();
        check_aquarium_effects();
        check_care_scene_cache();
        if (gallery) {
            capture_fish_materials(gallery);
            capture_aquarium_details(gallery);
            capture_typography(gallery);
        }
        if (content_gallery) capture_new_content(content_gallery);
        render_life_open();
        for (int category = 0; category < 5; category++) for (int page = 0; page < 2; page++) {
            g_home_category = category; g_home_page = page;
            render_life(&help_tank, full_frame, TANK_W);
            memcpy(repeated, full_frame, (size_t)TANK_W * TANK_H * sizeof *full_frame);
            ctx_t header = ctx_page(repeated, TANK_W);
            button(&header, 326, 8, 112, 36, 0x1c2f36, MSP_TEAL, "BACK", 2);
            assert(!memcmp(full_frame, repeated, (size_t)TANK_W * TANK_H * sizeof *full_frame));
        }
        for (int kind = 0; kind < 3; kind++) {
            int items = kind == 0 ? STAMP_CLEAN + 1 : kind == 1 ? 18 : 4;
            for (int item = 0; item < items; item++) {
                check_page_asset(kind, item, 100, 100);
                check_page_asset(kind, item, -10, -8);
                check_page_asset(kind, item, PAGE_W - 15, PAGE_H - 9);
            }
        }
        check_game_help();
        check_creative_games();
        check_practice_render();
        for (int seen = 0; seen < 2; seen++) {
            for (int species = -1; species <= VISITOR_SPECIES; species++) {
                check_wrapper(100, 100, 0, species, seen != 0, 0);
                check_wrapper(-10, -8, 0, species, seen != 0, 0);
                check_wrapper(PAGE_W - 15, PAGE_H - 9, 0, species, seen != 0, 0);
            }
            for (int item = 0; item < SD_CATALOG_COUNT; item++) {
                check_wrapper(100, 100, 1, item, seen != 0, 24);
                check_wrapper(-10, -8, 1, item, seen != 0, 24);
                check_wrapper(PAGE_W - 15, PAGE_H - 9, 1, item, seen != 0, 24);
                check_wrapper(100, 100, 1, item, seen != 0, 1);
                check_wrapper(100, 100, 1, item, seen != 0, 64);
            }
        }
    }
    assert(menu_errors == 0);
    printf("Page art: distinct games; stamps, themes, medals and %d menu screens fit at both scales.\n", menu_screens);
    puts("Wrappers: static, clipped and full/tile equivalent at both resolutions.");
    puts("Help/pause: all games mask gameplay and match tiled output at both resolutions.");
    puts("Polished art: distinct stamps, four-plus tones, clipped bounds and guarded 1/17-row tile parity at both resolutions.");
    puts("Tank materials: 45 dimensional ornaments, RGB565 contrast, night dimming, original bounds and arch opening.");
    puts("Fish materials: five RGB565 tones with unchanged polygon coverage and guarded one-row tile equality.");
    puts("Aquarium details: five visitors and food/bubbles stay bounded with guarded row parity; retired tools paint no stroke feedback.");
    puts("Typography: exact coverage/ink conservation for every UI glyph at native and fractional sizes; guarded row/region parity, identical ASCII/UI metrics at scales 1-6, and no new Jumbo clock cache fallbacks.");
    puts("Navigation: unified categories and companion BACK, no creature color route or historical lock targets; placement cycles originals and extra copies at both resolutions.");
    return 0;
}
