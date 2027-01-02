// Stand-in Wi-Fi for the emulator: any name joins its network card, and as much memory is taken as Wi-Fi needs.
#include "hal.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_netif.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIFI_MEMORY = 56 * 1024 };                       // in 4 KB pieces
static void *taken[WIFI_MEMORY / 4096];
static hal_wifi_t state;
static volatile bool wired;
static esp_ip4_addr_t address;

static void got_ip(void *unused, esp_event_base_t base, int32_t id, void *data) {
    address = ((ip_event_got_ip_t *)data)->ip_info.ip;
    wired = true;
}
static void plug_in(void) {
    static bool done;
    if (done) return;
    done = true;
    esp_netif_init();
    esp_event_loop_create_default();
    const esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *netif = esp_netif_new(&netif_config);
    const eth_mac_config_t mac = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy = ETH_PHY_DEFAULT_CONFIG();
    phy.autonego_timeout_ms = 100;
    const esp_eth_config_t config = ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mac), esp_eth_phy_new_generic(&phy));
    esp_eth_handle_t eth;
    ESP_ERROR_CHECK(esp_eth_driver_install(&config, &eth));
    esp_netif_attach(netif, esp_eth_new_netif_glue(eth));
    esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, got_ip, NULL);
    esp_eth_start(eth);
}

unsigned hal_wifi_scan(hal_network_t *out, unsigned most) {
    if (most) out[0] = (hal_network_t){.name = "Emulator", .strength = 3};
    return most ? 1 : 0;
}
bool hal_wifi_join(const char *name, const char *password) {
    plug_in();
    for (unsigned i = 0; i < sizeof(taken) / sizeof(*taken); i++) taken[i] = malloc(4096);
    state = WIFI_JOINING;
    return true;
}
bool hal_wifi_host(const char *name, const char *password) { return hal_wifi_join(name, password); }
hal_wifi_t hal_wifi_state(char text[16], unsigned *guests) {
    if (state == WIFI_JOINING && wired) state = WIFI_READY;
    snprintf(text, 16, IPSTR, IP2STR(&address));
    *guests = 1;
    return state;
}
void hal_wifi_off(void) {
    for (unsigned i = 0; i < sizeof(taken) / sizeof(*taken); i++) free(taken[i]);
    memset(taken, 0, sizeof(taken));
    state = WIFI_OFF;
}
uint32_t hal_dice(void) { return 123456; }
