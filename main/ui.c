// Runs the screens: keys, timers, drawing, saving. The screens are in ui_*.c.
#include "ui.h"
#include "picture.h"
#include "screens.h"
#include <stdlib.h>
#include <string.h>

enum { SAVE_DELAY_MS = 3000, TOAST_MS = 1300, BATTERY_MS = 30000, IDLE_MS = 1000, MAX_DEPTH = 10,
       ROLL_WAIT_MS = 1200, ROLL_MS = 30 };       // before a long title moves and at its end; for each pixel

ui_t ui;
static struct {
    const screen_t *stack[MAX_DEPTH];
    unsigned depth;
    uint16_t *strip;
    bool settings_unsaved, stats_unsaved, asleep;
    int64_t touched, changed, toast_until, battery_read;
    char toast[48];
    struct {
        int y, hidden, shown;           // of the long title on the screen; hidden 0 = none
        int64_t since, now;
        bool covered;                   // by the small menu
    } roll;
} run;

// ---- Brightness and colours --------------------------------------------------

unsigned ui_pixel_percent(void) {
    // The backlight has a floor, so the pixels carry the first few steps.
    static const uint8_t scale[] = {100, 30, 45, 60, 80};
    return ui.settings.brightness < COUNT(scale) ? scale[ui.settings.brightness] : 100;
}

pair_t ui_pair(bool page) {
    const settings_t *s = &ui.settings;
    if (s->theme < PRESET_COUNT) return presets[s->theme].pair;
    return page ? (pair_t){s->page_paper, s->page_ink} : (pair_t){s->app_paper, s->app_ink};
}

colors_t ui_colors(bool page) {
    const pair_t pair = ui_pair(page);
    return theme_colors(pair.paper, pair.ink, ui_pixel_percent());
}

void ui_change_brightness(int step) {
    const int level = ui.settings.brightness + step;
    if (level >= 1 && level <= BRIGHTNESS_LEVELS) ui.settings.brightness = level;
    hal_backlight(ui.settings.brightness);
    ui_settings_changed();
}

static void use_picture(void) {
    const settings_t *s = &ui.settings;
    const bool preset = s->theme < PRESET_COUNT;
    if (!ui.sd_ok || !s->picture_on) picture_use("");
    else if (!picture_use(preset ? s->theme_picture[s->theme] : s->picture) && preset) {
        char own[PICTURE_NAME];
        picture_scene_name(own, s->theme, presets[s->theme].scene);
        picture_use(own);
    }
}

void ui_theme_changed(void) {
    use_picture();
    ui_settings_changed();
}

// The C key: the next preset, and the user's own theme if there is one.
static void next_theme(void) {
    settings_t *s = &ui.settings;
    const bool own = s->picture[0] || s->page_paper || s->page_ink || s->app_paper || s->app_ink;
    s->theme = (s->theme + 1) % (PRESET_COUNT + own);
    ui_theme_changed();
    ui_toast(s->theme < PRESET_COUNT ? presets[s->theme].name : "Custom");
}

// ---- Key sounds --------------------------------------------------------------

static void use_sound(void) {
    hal_sound_volume(ui.settings.sound_volume);
    sound_use(ui.settings.sound_on ? ui.settings.sound : "");
}

void ui_sound_changed(void) {
    use_sound();
    ui_settings_changed();
}

void ui_click(void) {
    if (ui.settings.sound_on & (reader_active() ? SOUND_PAGE : SOUND_APP)) sound_play();
}

// ---- Saving ------------------------------------------------------------------

void ui_settings_changed(void) {
    run.settings_unsaved = ui.dirty = true;
    run.changed = hal_ms();
}

void ui_stats_changed(void) { run.stats_unsaved = true; }

void ui_save(void) {
    bool ok = true;
    if (run.settings_unsaved) ok = store_save_settings(&ui.settings);
    if (run.stats_unsaved) ok = stats_save() && ok;
    run.settings_unsaved = run.stats_unsaved = false;
    if (!ok) ui_toast("Could not save to SD card");
}

// ---- Moving between screens --------------------------------------------------

const screen_t *ui_screen(void) { return run.stack[run.depth - 1]; }

static void hide(void) {
    popup_close();
    if (ui_screen()->hide) ui_screen()->hide();
}

static void show(void) {
    ui.dirty = true;
    if (ui_screen()->show) ui_screen()->show();
}

void ui_open(const screen_t *screen) {
    if (run.depth) hide();
    if (run.depth == MAX_DEPTH) run.depth--;
    run.stack[run.depth++] = screen;
    show();
}

void ui_back(void) {
    hide();
    if (run.depth > 1) run.depth--;
    show();
}

void ui_back_to(const screen_t *screen) {
    while (run.depth > 1 && ui_screen() != screen) {
        hide();
        run.depth--;
    }
    show();
}

void ui_home(void) { ui_back_to(&home_screen); }

void ui_card_failed(void) {
    run.settings_unsaved = run.stats_unsaved = false;
    picture_close();
    ui_home();
    hal_sd_unmount();
    ui.sd_ok = false;
}

// ---- Drawing -----------------------------------------------------------------

void ui_toast(const char *text) {
    snprintf(run.toast, sizeof(run.toast), "%s", text);
    run.toast_until = hal_ms() + TOAST_MS;
    ui.dirty = true;
}

static int rolled(int64_t now) {
    const int way = run.roll.hidden * ROLL_MS, at = (now - run.roll.since) % (way + 2 * ROLL_WAIT_MS) - ROLL_WAIT_MS;
    return at < 0 ? 0 : at < way ? at / ROLL_MS : run.roll.hidden;
}

int ui_roll(int y, int hidden) {
    if (run.roll.covered) return -1;
    run.roll.y = y;
    run.roll.hidden = hidden;
    return run.roll.shown = rolled(run.roll.now);
}

static bool picture_wanted(bool page) {
    return ui.sd_ok && picture_ready() && ui.settings.picture_on & (page ? PICTURE_PAGE : PICTURE_APP);
}

static void draw_rows(int top, int end) {
    const bool page = reader_active();
    const bool picture = picture_wanted(page);
    colors_t c = ui_colors(page);
    if (picture) c.muted = gfx_mix(c.muted, c.ink, 110);        // soft text needs more strength on a picture
    // Text needs a calmer background on a page than on a menu.
    const unsigned strength = ui.settings.picture_strength * ui_pixel_percent() / (page ? 200 : 100);
    for (int y = top; y < end; y += STRIP_H) {
        const int rows = end - y < STRIP_H ? end - y : STRIP_H;
        ui.strip_y = y;
        gfx_begin(run.strip, y, rows, c.paper);
        if (picture) picture_draw(run.strip, y, rows, strength);
        run.roll.covered = popup_active();
        ui_screen()->draw(&c);
        run.roll.covered = false;
        if (popup_active()) popup_draw(&c);
        if (run.toast_until) {
            const int width = gfx_width(run.toast, strlen(run.toast), 100) + 16, x = (LCD_W - width) / 2;
            gfx_fill(x - 1, 55, width + 2, 22, c.muted);
            gfx_fill(x, 56, width, 20, c.paper);
            gfx_text(x + 8, 60, run.toast, c.ink, 100);
        }
        hal_present(y, rows, run.strip);
    }
}

static void draw(void) {
    run.roll.hidden = 0;
    run.roll.now = hal_ms();
    draw_rows(0, LCD_H);
}

// Only the rows of the long title, so the rest costs nothing.
static void draw_roll(int64_t now) {
    if (!run.roll.hidden || rolled(now) == run.roll.shown) return;
    run.roll.now = now;
    draw_rows(run.roll.y, run.roll.y + FONT_CELL);
}

void ui_busy(const char *text) {
    hal_trace(text);
    ui_toast(text);
    draw();
    run.toast_until = 0;
}

// ---- Main loop ---------------------------------------------------------------

static void load(void) {
    ui.sd_ok = hal_sd_mount();
    store_load_settings(&ui.settings);
    use_picture();
    use_sound();
    stats_load();
}

static void handle_key(hal_key_t key) {
    if (!ui.sd_ok) {                                    // home shows how to go on
        if (key.code != KEY_ENTER) return;
        load();
        hal_backlight(ui.settings.brightness);
        ui_home();
        return;
    }
    if (popup_active()) return popup_key(key);
    // While a name is typed every character belongs to it.
    if (key.code == KEY_CHAR && ui_screen() != &name_screen) {
        if (key.ch == '-' || key.ch == '=') {
            char text[32];
            ui_change_brightness(key.ch == '=' ? 1 : -1);
            snprintf(text, sizeof(text), "Brightness %u / %u", ui.settings.brightness, BRIGHTNESS_LEVELS);
            return ui_toast(text);
        }
        if (key.ch == 'c') return next_theme();
    }
    ui_screen()->key(key);
}

void ui_start(void) {
    run.strip = malloc(LCD_W * STRIP_H * sizeof(*run.strip));
    ui.battery = hal_battery();
    load();
    ui_open(&home_screen);
    char books[PATH_CAP_MAX];
    books_path(books);
    if (ui.sd_ok && (!ui.settings.books[0] || !path_exists(books))) ui_open(&welcome_screen);
    hal_backlight(ui.settings.brightness);
    run.touched = run.roll.since = hal_ms();
}

static void run_timers(int64_t now) {
    static const uint8_t screen_off_minutes[] = {1, 2, 5, 10, 0};
    const unsigned minutes = screen_off_minutes[ui.settings.screen_off];
    if (!run.asleep && minutes && now - run.touched > minutes * 60000) {
        reader_sleep();
        ui_save();
        hal_backlight(0);
        run.asleep = true;
    }
    if (run.toast_until && now >= run.toast_until) {
        run.toast_until = 0;
        ui.dirty = true;
    }
    if (now - run.battery_read > BATTERY_MS) {
        const int battery = hal_battery();
        run.battery_read = now;
        if (battery / 5 != ui.battery / 5 || (battery < 0) != (ui.battery < 0)) ui.dirty = true;
        ui.battery = battery;
    }
    if (run.settings_unsaved && now - run.changed > SAVE_DELAY_MS) ui_save();
}

void ui_step(void) {
    hal_key_t key;
    bool pressed = false;
    while (hal_key(&key)) {
        run.touched = run.roll.since = hal_ms();
        pressed = true;
        if (run.asleep) {                               // the waking key does nothing else
            run.asleep = false;
            reader_wake();
            ui.dirty = true;
            hal_backlight(ui.settings.brightness);
        } else {
            if (!ui_screen()->own_sound || popup_active()) ui_click();
            handle_key(key);
        }
    }
    const int64_t now = hal_ms();
    run_timers(now);
    const bool drawing = ui.dirty && !run.asleep;
    if (drawing) {
        ui.dirty = false;
        if (ui.sd_ok && ui_screen()->prepare) ui_screen()->prepare();
        draw();
    } else if (!run.asleep) draw_roll(now);
    reader_tick(drawing);
    if (ui.sd_ok && ui_screen()->tick) ui_screen()->tick();
    if (ui.sd_ok && !run.asleep && !popup_active() && now - run.touched > IDLE_MS && ui_screen()->idle) ui_screen()->idle();
    if (!pressed) hal_sleep(run.asleep ? 60 : 10);
}
