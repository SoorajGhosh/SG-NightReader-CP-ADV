// Cardputer ADV: ST7789 on SPI2, TCA8418 keyboard on I2C, microSD on SPI3,
// ES8311 sound chip on I2S1 and the keyboard's I2C bus.
// Pins and init sequence follow cardputer-adv-pocketjs (MIT, (c) 2026 dj-oyu);
// the sound chip's registers also match M5Unified (MIT, (c) 2021 M5Stack).
#include "hal.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "driver/ledc.h"
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_app_desc.h"
#include "esp_check.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"
#include <stdio.h>
#include <string.h>

enum {
    LCD_MOSI = 35, LCD_CLK = 36, LCD_CS = 37, LCD_DC = 34, LCD_RST = 33, LCD_BL = 38,
    LCD_X = 40, LCD_Y = 53, SD_CS = 12, SD_MOSI = 14, SD_MISO = 39, SD_CLK = 40,
    KBD_SDA = 8, KBD_SCL = 9, KBD_ADDR = 0x34, BL_BITS = 12, BL_HZ = 256,
    I2S_BCLK = 41, I2S_WS = 43, I2S_DOUT = 42, CODEC_ADDR = 0x18
};
#define SD_ROOT "/sdcard"

static const char *const TAG = "board";
static spi_device_handle_t lcd;
static i2c_master_bus_handle_t i2c;
static i2c_master_dev_handle_t keyboard, codec;
static sdmmc_card_t *card;
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t adc_cali;

// ---- Display ---------------------------------------------------------------

static void lcd_send(bool data, const void *bytes, size_t n) {
    gpio_set_level(LCD_DC, data);
    spi_transaction_t t = {.length = n * 8, .tx_buffer = bytes};
    ESP_ERROR_CHECK(spi_device_polling_transmit(lcd, &t));
}

static void lcd_command(uint8_t command, const void *data, size_t n) {
    // The driver bounces small stack buffers through DMA-capable memory.
    lcd_send(false, &command, 1);
    if (n) lcd_send(true, data, n);
}

static void lcd_init(void) {
    const gpio_config_t out = {.pin_bit_mask = 1ULL << LCD_RST | 1ULL << LCD_DC | 1ULL << LCD_BL,
                               .mode = GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&out));
    gpio_set_level(LCD_BL, 0);
    gpio_set_level(LCD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(120));

    const spi_bus_config_t bus = {.mosi_io_num = LCD_MOSI, .miso_io_num = -1, .sclk_io_num = LCD_CLK,
                                  .quadwp_io_num = -1, .quadhd_io_num = -1,
                                  .max_transfer_sz = LCD_W * STRIP_H * 2};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    const spi_device_interface_config_t dev = {.clock_speed_hz = 40000000, .spics_io_num = LCD_CS,
                                               .queue_size = 1};
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &lcd));

    lcd_command(0x01, NULL, 0);                              // reset
    vTaskDelay(pdMS_TO_TICKS(150));
    lcd_command(0x11, NULL, 0);                              // sleep out
    vTaskDelay(pdMS_TO_TICKS(120));
    lcd_command(0x3a, (uint8_t[]){0x55}, 1);                 // RGB565
    lcd_command(0x36, (uint8_t[]){0x60}, 1);                 // landscape
    lcd_command(0xb0, (uint8_t[]){0x00, 0xf8}, 2);           // little-endian pixels
    lcd_command(0x21, NULL, 0);                              // inversion on (IPS)
}

static bool dimmable;

static void backlight_init(void) {
    const ledc_timer_config_t timer = {.speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = BL_BITS,
                                       .timer_num = LEDC_TIMER_0, .freq_hz = BL_HZ,
                                       .clk_cfg = LEDC_AUTO_CLK};
    const ledc_channel_config_t channel = {.gpio_num = LCD_BL, .speed_mode = LEDC_LOW_SPEED_MODE,
                                           .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0};
    dimmable = ledc_timer_config(&timer) == ESP_OK && ledc_channel_config(&channel) == ESP_OK;
}

void hal_backlight(unsigned level) {
    // Per mille. M5Launcher never drives this light below a third, so neither
    // do we; the UI dims its colours for the steps that share the floor.
    static const uint16_t duty[BRIGHTNESS_LEVELS + 1] =
        {0, 335, 335, 335, 335, 335, 400, 500, 650, 800, 1000};
    if (level > BRIGHTNESS_LEVELS) level = BRIGHTNESS_LEVELS;
    if (!dimmable) {                                         // a lit screen beats a dark one
        gpio_set_level(LCD_BL, level > 0);
        return;
    }
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, ((1u << BL_BITS) * duty[level]) / 1000);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void hal_present(int y, int rows, const uint16_t *pixels) {
    const unsigned x0 = LCD_X, x1 = LCD_X + LCD_W - 1, y0 = LCD_Y + y, y1 = y0 + rows - 1;
    lcd_command(0x2a, (uint8_t[]){x0 >> 8, x0 & 255, x1 >> 8, x1 & 255}, 4);
    lcd_command(0x2b, (uint8_t[]){y0 >> 8, y0 & 255, y1 >> 8, y1 & 255}, 4);
    lcd_command(0x2c, pixels, LCD_W * rows * 2);
}

// ---- Keyboard --------------------------------------------------------------

static esp_err_t kbd_write(uint8_t reg, uint8_t value) {
    return i2c_master_transmit(keyboard, (uint8_t[]){reg, value}, 2, 30);
}

static esp_err_t kbd_read(uint8_t reg, uint8_t *value) {
    return i2c_master_transmit_receive(keyboard, &reg, 1, value, 1, 30);
}

static esp_err_t kbd_init(void) {
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0, .sda_io_num = KBD_SDA, .scl_io_num = KBD_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true};
    const i2c_device_config_t device = {.dev_addr_length = I2C_ADDR_BIT_LEN_7,
                                        .device_address = KBD_ADDR, .scl_speed_hz = 400000};
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &i2c), TAG, "i2c");
    esp_err_t found = ESP_FAIL;
    for (int i = 0; i < 5 && found != ESP_OK; i++) {
        if (i) vTaskDelay(pdMS_TO_TICKS(20));
        found = i2c_master_probe(i2c, KBD_ADDR, 50);
    }
    ESP_RETURN_ON_ERROR(found, TAG, "keyboard");
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(i2c, &device, &keyboard), TAG, "keyboard");
    // 7 x 8 matrix, key events only, then an empty FIFO.
    static const uint8_t setup[][2] = {{0x1d, 0x7f}, {0x1e, 0xff}, {0x1f, 0}, {0x29, 0},
                                       {0x2a, 0}, {0x2b, 0}, {0x01, 0x01}};
    for (unsigned i = 0; i < sizeof(setup) / sizeof(setup[0]); i++)
        ESP_RETURN_ON_ERROR(kbd_write(setup[i][0], setup[i][1]), TAG, "keyboard");
    uint8_t drop;
    for (int i = 0; i < 10; i++) kbd_read(0x04, &drop);
    return kbd_write(0x02, 0x1f);
}

static bool typing;
void hal_typing(bool on) { typing = on; }

bool hal_key(hal_key_t *out) {
    static const char plain[4][15] = {"`1234567890-=\b", "\tqwertyuiop[]\\",
                                      "\0\0asdfghjkl;'\n", "\0\0\0zxcvbnm,./ "};
    static const char shifted[4][15] = {"~!@#$%^&*()_+\b", "\tQWERTYUIOP{}|",
                                        "\0\0ASDFGHJKL:\"\n", "\0\0\0ZXCVBNM<>? "};
    static bool fn, shift;
    uint8_t count, event;
    if (kbd_read(0x03, &count) != ESP_OK || !(count & 15) || kbd_read(0x04, &event) != ESP_OK) return false;
    kbd_write(0x02, 0x1f);
    const int code = (event & 0x7f) - 1;
    if (code < 0 || code / 10 >= 7 || code % 10 >= 8) return false;
    const int row = code % 10 % 4, col = code / 10 * 2 + (code % 10 >= 4);
    const bool pressed = event & 0x80;
    if (row == 2 && col == 0) fn = pressed;
    if (row == 2 && col == 1) shift = pressed;
    const char ch = plain[row][col];
    if (!pressed || !ch) return false;
    // The arrows are printed on ; , . / and need Fn only while typing. Esc is on `, so only ~ can be typed.
    if (typing && !fn && (strchr(";,./", ch) || (shift && ch == '`'))) {
        *out = (hal_key_t){KEY_CHAR, shift ? shifted[row][col] : ch};
        return true;
    }
    key_code_t key = KEY_CHAR;
    switch (ch) {
        case '`': key = KEY_BACK; break;
        case '\n': key = KEY_ENTER; break;
        case '\t': key = KEY_TAB; break;
        case '\b': key = KEY_DELETE; break;
        case ';': key = KEY_UP; break;
        case '.': key = KEY_DOWN; break;
        case ',': key = KEY_LEFT; break;
        case '/': key = KEY_RIGHT; break;
        default: if (fn) return false;
    }
    *out = (hal_key_t){key, typing && shift && key == KEY_CHAR ? shifted[row][col] : ch};
    return true;
}

// ---- Sound -----------------------------------------------------------------

// A task of its own feeds the speaker, so a key is never held up by its sound. The chip is
// switched on for the first one and off again after a while without any.
enum { DMA_BLOCKS = 4, BLOCK = 128, SPEAKER_IDLE_MS = 30000 };     // 8 ms a block
static i2s_chan_handle_t speaker;       // used by the sound task only
static struct {
    SemaphoreHandle_t lock;             // for the two below
    const int16_t *samples;
    unsigned left;
    TaskHandle_t task;
    volatile uint8_t volume;
} sound = {.volume = 5};

static esp_err_t codec_write(uint8_t reg, uint8_t value) {
    return i2c_master_transmit(codec, (uint8_t[]){reg, value}, 2, 30);
}

// Register steps of half a decibel: 0xbf plays a sound as it is, each level below is 4 dB less.
static uint8_t codec_volume(void) { return 0xbf - (10 - sound.volume) * 8; }

static void speaker_close(void) {
    if (!speaker) return;
    codec_write(0x32, 0);
    i2s_channel_disable(speaker);
    i2s_del_channel(speaker);
    speaker = NULL;
}

static bool speaker_open(void) {
    if (speaker) return true;
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    channel.dma_desc_num = DMA_BLOCKS;
    channel.dma_frame_num = BLOCK;
    channel.auto_clear = true;                               // silence between two sounds
    const i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SOUND_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = I2S_BCLK, .ws = I2S_WS, .dout = I2S_DOUT,
                     .din = I2S_GPIO_UNUSED}};
    if (i2s_new_channel(&channel, &speaker, NULL) != ESP_OK) {
        speaker = NULL;
        return false;
    }
    // The chip takes its clock from BCLK, so I2S must run before it is set up.
    static const uint8_t setup[][2] = {{0x00, 0x80}, {0x01, 0xb5}, {0x02, 0x18}, {0x0d, 0x01},
                                       {0x12, 0x00}, {0x13, 0x10}, {0x32, 0x00}, {0x37, 0x08}};
    const bool enabled = i2s_channel_init_std_mode(speaker, &config) == ESP_OK && i2s_channel_enable(speaker) == ESP_OK;
    bool ok = enabled;
    for (unsigned i = 0; ok && i < sizeof(setup) / sizeof(setup[0]); i++) {
        ok = codec_write(setup[i][0], setup[i][1]) == ESP_OK;
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    if (ok) return true;
    if (enabled) i2s_channel_disable(speaker);
    i2s_del_channel(speaker);
    speaker = NULL;
    return false;
}

// The next block in stereo, the end filled up with silence. False when nothing is left.
static bool next_block(int16_t block[BLOCK * 2]) {
    xSemaphoreTake(sound.lock, portMAX_DELAY);
    const unsigned count = sound.left < BLOCK ? sound.left : BLOCK;
    for (unsigned i = 0; i < BLOCK; i++) block[2 * i] = block[2 * i + 1] = i < count ? sound.samples[i] : 0;
    sound.samples += count;
    sound.left -= count;
    xSemaphoreGive(sound.lock);
    return count > 0;
}

static void sound_task(void *unused) {
    int16_t block[BLOCK * 2];
    uint8_t volume = 0;
    for (;;) {
        if (!ulTaskNotifyTake(true, speaker ? pdMS_TO_TICKS(SPEAKER_IDLE_MS) : portMAX_DELAY)) {
            speaker_close();
            volume = 0;
            continue;
        }
        if (!speaker_open()) {
            hal_sound_stop();
            continue;
        }
        if (volume != codec_volume()) codec_write(0x32, volume = codec_volume());
        size_t written;
        while (next_block(block) && i2s_channel_write(speaker, block, sizeof(block), &written, 1000) == ESP_OK) {}
    }
}

static bool sound_start(void) {
    static bool tried;
    if (tried) return sound.task != NULL;
    tried = true;
    const i2c_device_config_t device = {.dev_addr_length = I2C_ADDR_BIT_LEN_7,
                                        .device_address = CODEC_ADDR, .scl_speed_hz = 100000};
    if (i2c_master_probe(i2c, CODEC_ADDR, 50) != ESP_OK ||
        i2c_master_bus_add_device(i2c, &device, &codec) != ESP_OK || !(sound.lock = xSemaphoreCreateMutex())) return false;
    // On the other core, and before the reader if both want one.
    if (xTaskCreatePinnedToCore(sound_task, "sound", 4096, NULL, 6, &sound.task, 0) != pdPASS) sound.task = NULL;
    return sound.task != NULL;
}

void hal_sound_play(const int16_t *samples, unsigned count) {
    if (!sound_start()) return;
    xSemaphoreTake(sound.lock, portMAX_DELAY);
    sound.samples = samples;
    sound.left = count;
    xSemaphoreGive(sound.lock);
    xTaskNotifyGive(sound.task);
}

void hal_sound_stop(void) {
    if (!sound.task) return;
    xSemaphoreTake(sound.lock, portMAX_DELAY);
    sound.left = 0;
    xSemaphoreGive(sound.lock);
}

void hal_sound_volume(unsigned level) { if (level >= 1 && level <= 10) sound.volume = level; }

// ---- Battery ---------------------------------------------------------------

static void battery_init(void) {
    const adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    const adc_oneshot_chan_cfg_t channel = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    const adc_cali_curve_fitting_config_t cali = {.unit_id = ADC_UNIT_1, .chan = ADC_CHANNEL_9,
                                                  .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    if (adc_oneshot_new_unit(&unit, &adc) != ESP_OK ||
        adc_oneshot_config_channel(adc, ADC_CHANNEL_9, &channel) != ESP_OK ||
        adc_cali_create_scheme_curve_fitting(&cali, &adc_cali) != ESP_OK) adc_cali = NULL;
}

int hal_battery(void) {
    static const struct { int mv, percent; } curve[] = {
        {3300, 0}, {3600, 10}, {3700, 25}, {3800, 50}, {3950, 75}, {4150, 100}};
    if (!adc_cali) return -1;
    int total = 0, raw, mv;
    for (int i = 0; i < 8; i++) {
        if (adc_oneshot_read(adc, ADC_CHANNEL_9, &raw) != ESP_OK ||
            adc_cali_raw_to_voltage(adc_cali, raw, &mv) != ESP_OK) return -1;
        total += mv;
    }
    mv = total * 2 / 8;                                      // 1:2 divider
    if (mv <= curve[0].mv) return 0;
    for (unsigned i = 1; i < sizeof(curve) / sizeof(curve[0]); i++)
        if (mv < curve[i].mv)
            return curve[i - 1].percent + (mv - curve[i - 1].mv) *
                   (curve[i].percent - curve[i - 1].percent) / (curve[i].mv - curve[i - 1].mv);
    return 100;
}

// ---- microSD ---------------------------------------------------------------

uint64_t hal_sd_free(void) {
    uint64_t total, left;
    return esp_vfs_fat_info(SD_ROOT, &total, &left) == ESP_OK ? left : 0;
}

bool hal_sd_mount(void) {
    static bool bus_ready;
    if (card) return true;
    if (!bus_ready) {
        const spi_bus_config_t bus = {.mosi_io_num = SD_MOSI, .miso_io_num = SD_MISO, .sclk_io_num = SD_CLK,
                                      .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 4096};
        if (spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
        bus_ready = true;
    }
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.gpio_cs = SD_CS;
    slot.host_id = SPI3_HOST;
    const esp_vfs_fat_sdmmc_mount_config_t config = {.format_if_mount_failed = false, .max_files = 8};
    static const int khz[] = {20000, 10000, 4000};
    for (unsigned i = 0; i < sizeof(khz) / sizeof(khz[0]); i++) {
        sdmmc_host_t host = SDSPI_HOST_DEFAULT();
        host.slot = SPI3_HOST;
        host.max_freq_khz = khz[i];
        if (esp_vfs_fat_sdspi_mount(SD_ROOT, &host, &slot, &config, &card) == ESP_OK) return true;
        card = NULL;
    }
    return false;
}

void hal_sd_unmount(void) {
    if (card) esp_vfs_fat_sdcard_unmount(SD_ROOT, card);
    card = NULL;
}

const char *hal_sd_root(void) { return SD_ROOT; }

// ---- System ----------------------------------------------------------------

int64_t hal_ms(void) { return esp_timer_get_time() / 1000; }

void hal_sleep(unsigned ms) {
    const TickType_t ticks = pdMS_TO_TICKS(ms);
    vTaskDelay(ticks ? ticks : 1);
}

// Survives a crash or restart, but not a power cut.
static RTC_NOINIT_ATTR struct { uint32_t magic; char step[40]; } trace;
enum { TRACE_MAGIC = 0x4e52744b };

const char *hal_version(void) { return esp_app_get_description()->version; }

void hal_trace(const char *step) {
    trace.magic = TRACE_MAGIC;
    strlcpy(trace.step, step, sizeof(trace.step));
}

static void report_crash(void (*status)(const char *step)) {
    const esp_reset_reason_t reason = esp_reset_reason();
    if (trace.magic != TRACE_MAGIC || (reason != ESP_RST_PANIC && reason != ESP_RST_INT_WDT &&
        reason != ESP_RST_TASK_WDT && reason != ESP_RST_WDT && reason != ESP_RST_BROWNOUT)) return;
    char text[64];
    trace.step[sizeof(trace.step) - 1] = 0;
    snprintf(text, sizeof(text), "Error %d: %s", reason, trace.step);
    status(text);
    vTaskDelay(pdMS_TO_TICKS(6000));
}

const char *hal_start(void (*status)(const char *step)) {
    lcd_init();
    // Clear the panel's power-on noise before the light comes up.
    static const uint16_t black[LCD_W];
    for (int y = 0; y < LCD_H; y++) hal_present(y, 1, black);
    lcd_command(0x29, NULL, 0);                              // display on
    backlight_init();
    hal_backlight(BRIGHTNESS_LEVELS);
    report_crash(status);
    status("Starting: battery");
    battery_init();
    status("Starting: keyboard");
    return kbd_init() == ESP_OK ? NULL : "Keyboard not found (is this an ADV?)";
}
