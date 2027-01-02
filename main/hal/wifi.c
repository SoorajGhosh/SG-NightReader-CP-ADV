// Wi-Fi: joins a network, or makes one of its own. Nothing is running, and no memory used, until it is asked for.
#include "hal.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TRIES = 4, MOST_GUESTS = 6 };

static struct {
    esp_netif_t *netif;
    esp_event_handler_instance_t on_wifi, on_ip;
    volatile hal_wifi_t state;
    volatile unsigned guests;
    volatile int tries;
    bool on, joining;
    esp_ip4_addr_t address;
} wifi;

static void event(void *unused, esp_event_base_t base, int32_t id, void *data) {
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        wifi.address = ((ip_event_got_ip_t *)data)->ip_info.ip;
        wifi.tries = TRIES;
        wifi.state = WIFI_READY;
    } else if (base != WIFI_EVENT) return;
    else if (id == WIFI_EVENT_STA_DISCONNECTED && wifi.joining) {
        const bool again = wifi.tries-- > 0;                // the first try often fails after a restart
        wifi.state = again ? WIFI_JOINING : WIFI_FAILED;
        if (again) esp_wifi_connect();
    } else if (id == WIFI_EVENT_AP_STACONNECTED) wifi.guests++;
    else if (id == WIFI_EVENT_AP_STADISCONNECTED && wifi.guests) wifi.guests--;
}

static bool start(wifi_mode_t mode, wifi_config_t *config) {
    static bool prepared;
    hal_wifi_off();
    if (!prepared) prepared = esp_netif_init() == ESP_OK && esp_event_loop_create_default() == ESP_OK;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = 0;                                    // M5Launcher and its apps share that memory
    if (!prepared || esp_wifi_init(&init) != ESP_OK) return false;
    wifi.on = true;
    wifi.netif = mode == WIFI_MODE_AP ? esp_netif_create_default_wifi_ap() : esp_netif_create_default_wifi_sta();
    const bool ok = wifi.netif &&
        esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event, NULL, &wifi.on_wifi) == ESP_OK &&
        esp_event_handler_instance_register(IP_EVENT, ESP_EVENT_ANY_ID, event, NULL, &wifi.on_ip) == ESP_OK &&
        esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK && esp_wifi_set_mode(mode) == ESP_OK &&
        (!config || esp_wifi_set_config(mode == WIFI_MODE_AP ? WIFI_IF_AP : WIFI_IF_STA, config) == ESP_OK) &&
        esp_wifi_start() == ESP_OK && esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK;
    if (!ok) hal_wifi_off();
    return ok;
}

void hal_wifi_off(void) {
    wifi.joining = false;
    if (wifi.on) {
        if (wifi.on_wifi) esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi.on_wifi);
        if (wifi.on_ip) esp_event_handler_instance_unregister(IP_EVENT, ESP_EVENT_ANY_ID, wifi.on_ip);
        esp_wifi_stop();
        esp_wifi_deinit();
        if (wifi.netif) esp_netif_destroy_default_wifi(wifi.netif);
    }
    memset(&wifi, 0, sizeof(wifi));
}

unsigned hal_wifi_scan(hal_network_t *out, unsigned most) {
    if (!start(WIFI_MODE_STA, NULL)) return 0;
    uint16_t found = 24;
    unsigned count = 0;
    wifi_ap_record_t *records = malloc(found * sizeof(*records));
    if (records && esp_wifi_scan_start(NULL, true) == ESP_OK && esp_wifi_scan_get_ap_records(&found, records) == ESP_OK)
        for (unsigned i = 0; i < found && count < most; i++) {     // strongest first
            const char *name = (const char *)records[i].ssid;
            bool known = !name[0];
            for (unsigned k = 0; k < count; k++) known = known || !strcmp(out[k].name, name);
            if (known) continue;
            snprintf(out[count].name, sizeof(out->name), "%s", name);
            out[count].strength = records[i].rssi > -55 ? 3 : records[i].rssi > -70 ? 2 : 1;
            out[count++].locked = records[i].authmode != WIFI_AUTH_OPEN;
        }
    free(records);
    hal_wifi_off();
    return count;
}

bool hal_wifi_join(const char *name, const char *password) {
    wifi_config_t config = {.sta = {.scan_method = WIFI_ALL_CHANNEL_SCAN, .pmf_cfg = {.capable = true}}};
    memcpy(config.sta.ssid, name, strnlen(name, sizeof(config.sta.ssid)));
    memcpy(config.sta.password, password, strnlen(password, sizeof(config.sta.password)));
    if (!start(WIFI_MODE_STA, &config)) return false;
    wifi.state = WIFI_JOINING;
    wifi.tries = TRIES;
    wifi.joining = true;
    return esp_wifi_connect() == ESP_OK;
}

bool hal_wifi_host(const char *name, const char *password) {
    wifi_config_t config = {.ap = {.max_connection = MOST_GUESTS, .authmode = WIFI_AUTH_WPA2_PSK, .channel = 6}};
    config.ap.ssid_len = strnlen(name, sizeof(config.ap.ssid));
    memcpy(config.ap.ssid, name, config.ap.ssid_len);
    snprintf((char *)config.ap.password, sizeof(config.ap.password), "%s", password);
    esp_netif_ip_info_t ip;
    if (!start(WIFI_MODE_AP, &config) || esp_netif_get_ip_info(wifi.netif, &ip) != ESP_OK) return false;
    wifi.address = ip.ip;
    wifi.state = WIFI_READY;
    return true;
}

hal_wifi_t hal_wifi_state(char address[16], unsigned *guests) {
    snprintf(address, 16, IPSTR, IP2STR(&wifi.address));
    *guests = wifi.guests;
    return wifi.state;
}

uint32_t hal_dice(void) { return esp_random(); }
