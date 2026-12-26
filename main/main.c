#include "gfx.h"
#include "hal.h"
#include "ui.h"
#include "esp_app_desc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>

static void show(const char *message) {
    uint16_t *strip = malloc(LCD_W * STRIP_H * sizeof(*strip));
    if (!strip) return;
    char title[48];
    snprintf(title, sizeof(title), "SG-NightReader %s", esp_app_get_description()->version);
    for (int y = 0; y < LCD_H; y += STRIP_H) {
        gfx_begin(strip, y, STRIP_H, 0);
        gfx_text(6, 40, title, gfx_rgb(255, 255, 255), 150);
        gfx_text(6, 70, message, gfx_rgb(255, 170, 70), 100);
        hal_present(y, STRIP_H, strip);
    }
    free(strip);
}

static void status(const char *step) {
    hal_trace(step);
    show(step);
}

static void reader_task(void *unused) {
    const char *failure = hal_init(status);
    if (failure) {
        show(failure);
        vTaskDelete(NULL);
    }
    status("Starting: SD card");
    ui_start();
    hal_trace("running");
    for (;;) ui_step();
}

void app_main(void) {
    // SVG and JPEG decoding need a deep stack.
    xTaskCreatePinnedToCore(reader_task, "reader", 28 * 1024, NULL, 5, NULL, 1);
}
