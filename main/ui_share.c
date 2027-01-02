// Books over Wi-Fi: the address and code for the web page, and choosing a network.
#include "qrcodegen.h"
#include "screens.h"
#include "share.h"
#include <string.h>

enum {
    KNOWN = 4, FOUND = 14, OWN_PASSWORD = 8, TICK_MS = 300, UNUSED_MS = 15 * 60000,
    QR_VERSION = 5, QR_BOX = 101, SIDE = 116            // SIDE: where the text beside the QR code starts
};
static const char OWN_NAME[] = "NightReader";

static const screen_t networks_screen;

// ---- Known networks: wifi.txt ------------------------------------------------

typedef struct { char name[33], password[64]; } network_t;
static struct {
    network_t known[KNOWN];                 // used last first
    char own_password[OWN_PASSWORD + 1];    // of the Cardputer's own network; made once
    bool own;                               // that one is in use
} saved;

static void load_networks(void) {
    memset(&saved, 0, sizeof(saved));
    FILE *file = store_read_text("wifi");
    if (!file) return;
    char line[128];
    for (int at = -1; store_line(file, line, sizeof(line));) {
        char *value = strchr(line, '=');
        if (!value) continue;
        *value++ = 0;
        if (!strcmp(line, "network") && at < KNOWN - 1) snprintf(saved.known[++at].name, sizeof(saved.known[0].name), "%s", value);
        if (!strcmp(line, "password") && at >= 0) snprintf(saved.known[at].password, sizeof(saved.known[0].password), "%s", value);
        if (!strcmp(line, "own_password") && strlen(value) == OWN_PASSWORD) strcpy(saved.own_password, value);
        if (!strcmp(line, "own")) saved.own = value[0] == '1' && saved.own_password[0];
    }
    fclose(file);
}

static void save_networks(void) {
    FILE *file = store_write_text("wifi");
    if (!file) return;
    fprintf(file, "own=%d\nown_password=%s\n", saved.own, saved.own_password);
    for (unsigned i = 0; i < KNOWN && saved.known[i].name[0]; i++)
        fprintf(file, "network=%s\npassword=%s\n", saved.known[i].name, saved.known[i].password);
    store_commit_text(file, "wifi");
}

static network_t *known_network(const char *name) {
    for (unsigned i = 0; i < KNOWN; i++) if (saved.known[i].name[0] && !strcmp(saved.known[i].name, name)) return &saved.known[i];
    return NULL;
}

// ---- Sharing -----------------------------------------------------------------

typedef enum { STAGE_NONE, STAGE_JOINING, STAGE_FAILED, STAGE_INVITE, STAGE_READY } stage_t;     // INVITE: into our own network
typedef struct {
    stage_t stage;
    unsigned saved, percent;
    bool moving;
} view_t;
static struct {
    network_t network;                      // in use, or to be used; its name is empty until one is chosen
    bool own, serving;
    char code[SHARE_CODE_LEN + 1], address[16], qr_text[96];
    uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];
    int qr_size;                            // 0: none
    view_t view;
    int64_t ticked;
} sharing;

static const share_hooks_t hooks = {path_move, folder_delete, is_category};

static void make_qr(const char *text) {
    if (!strcmp(text, sharing.qr_text)) return;
    uint8_t work[sizeof(sharing.qr)];
    snprintf(sharing.qr_text, sizeof(sharing.qr_text), "%s", text);
    const bool ok = qrcodegen_encodeText(text, work, sharing.qr, qrcodegen_Ecc_LOW, 1, QR_VERSION, qrcodegen_Mask_AUTO, true);
    sharing.qr_size = ok ? qrcodegen_getSize(sharing.qr) : 0;
}

static void use_network(const char *name, const char *password, bool own) {
    network_t chosen = {0};                                 // `name` may be the one in use
    snprintf(chosen.name, sizeof(chosen.name), "%s", name);
    snprintf(chosen.password, sizeof(chosen.password), "%s", password);
    sharing.network = chosen;
    sharing.own = own;
}

static void remember_network(void) {
    saved.own = sharing.own;
    if (!sharing.own) {
        const network_t *old = known_network(sharing.network.name);
        const unsigned at = old ? old - saved.known : KNOWN - 1;
        memmove(saved.known + 1, saved.known, at * sizeof(network_t));
        saved.known[0] = sharing.network;
    }
    save_networks();
}

static void start_serving(void) {
    char books[PATH_CAP_MAX];
    books_path(books);
    snprintf(sharing.code, sizeof(sharing.code), "%06u", (unsigned)(hal_dice() % 1000000));
    sharing.serving = share_start(books, sharing.code, &hooks);
    if (sharing.serving) remember_network();
    else ui_toast("The web page did not start");
}

static void share_show(void) {
    sharing.view = (view_t){.stage = STAGE_NONE};
    sharing.ticked = 0;
    sharing.qr_text[0] = sharing.qr_size = 0;
    if (!sharing.network.name[0]) return;
    sharing.view.stage = STAGE_JOINING;
    ui_busy("Starting Wi-Fi...");
    const bool ok = sharing.own ? hal_wifi_host(sharing.network.name, sharing.network.password)
                                : hal_wifi_join(sharing.network.name, sharing.network.password);
    if (!ok) {
        hal_wifi_off();
        sharing.view.stage = STAGE_FAILED;
    }
}

static void share_hide(void) {
    if (sharing.serving) share_stop();
    sharing.serving = false;
    hal_wifi_off();
}

static void share_tick(void) {
    const int64_t now = hal_ms();
    if (sharing.serving) share_work();
    if (sharing.view.stage <= STAGE_NONE || sharing.view.stage == STAGE_FAILED || now - sharing.ticked < TICK_MS) return;
    sharing.ticked = now;
    unsigned guests;
    view_t view = {.stage = STAGE_JOINING};
    const hal_wifi_t wifi = hal_wifi_state(sharing.address, &guests);
    if (wifi == WIFI_READY) {
        if (!sharing.serving) start_serving();
        const share_status_t status = share_status();
        if (sharing.serving && now - status.used > UNUSED_MS) {
            ui_back();
            return ui_toast("Wi-Fi off: not used");
        }
        char text[96];
        view.stage = !sharing.serving ? STAGE_FAILED : sharing.own && !guests ? STAGE_INVITE : STAGE_READY;
        if (view.stage == STAGE_INVITE) snprintf(text, sizeof(text), "WIFI:T:WPA;S:%s;P:%s;;", sharing.network.name, sharing.network.password);
        else snprintf(text, sizeof(text), "http://%s/#%s", sharing.address, sharing.code);
        make_qr(text);
        view.saved = status.saved;
        view.moving = status.name[0] != 0;
        view.percent = view.moving && status.total ? status.done * 100 / status.total : 0;
    } else if (wifi != WIFI_JOINING) view.stage = STAGE_FAILED;
    if (view.stage == STAGE_FAILED) share_hide();
    if (view.stage != sharing.view.stage || view.saved != sharing.view.saved || view.moving != sharing.view.moving ||
        view.percent != sharing.view.percent) ui.dirty = true;
    sharing.view = view;
}

static void draw_qr(const colors_t *c) {
    const int scale = QR_BOX / (sharing.qr_size + 4), size = (sharing.qr_size + 4) * scale;     // with its white border
    const int left = 6 + (QR_BOX - size) / 2, top = 18 + (QR_BOX - size) / 2;
    (void)c;
    gfx_fill(left, top, size, size, 0xffff);
    for (int y = 0; y < sharing.qr_size; y++)
        for (int x = 0; x < sharing.qr_size; x++)
            if (qrcodegen_getModule(sharing.qr, x, y)) gfx_fill(left + (x + 2) * scale, top + (y + 2) * scale, scale, scale, 0);
}

// To be read from across the desk and typed in. Bold: each letter is drawn again beside itself, and set wider apart.
static void draw_bright(int y, const char *text, int scale, const colors_t *c) {
    gfx_fill(SIDE, y, LIST_RIGHT - SIDE, 12 * scale + (scale > 1 ? 7 : 3), c->ink);
    const int width = (gfx_width(text, strlen(text), 100) + strlen(text) - 1) * scale;
    int x = (SIDE + LIST_RIGHT - width) / 2;
    for (; *text; text++) {
        const char letter[] = {*text, 0};
        for (int i = 0; i <= scale; i++) gfx_text(x + i, y + 2 * scale, letter, c->paper, 100 * scale);
        x += (gfx_width(letter, 1, 100) + 1) * scale;
    }
}

static void share_draw(const colors_t *c) {
    const view_t *v = &sharing.view;
    char text[80];
    draw_header("Upload books", NULL, c);
    if (v->stage < STAGE_INVITE) {
        snprintf(text, sizeof(text), v->stage == STAGE_JOINING ? "Joining %s..." : "Could not join %s", sharing.network.name);
        draw_fitted(LIST_LEFT, 40, v->stage ? text : "No Wi-Fi network chosen yet.", LIST_RIGHT - LIST_LEFT, c->ink);
        if (v->stage == STAGE_FAILED) gfx_text(LIST_LEFT, 56, "Is the password right, and is it near?", c->muted, 100);
        return draw_hint(v->stage == STAGE_FAILED ? "Enter again  Tab network  Esc back" : "Tab network  Esc back", c);
    }
    if (sharing.qr_size) draw_qr(c);
    const bool invite = v->stage == STAGE_INVITE;
    char code[12];
    snprintf(code, sizeof(code), "%.3s %.3s", sharing.code, sharing.code + 3);
    const char *const lines[][2] = {
        {invite ? "1. Join this Wi-Fi" : "Use the same Wi-Fi", sharing.network.name},
        {invite ? "Password" : "Open in a browser", invite ? sharing.network.password : sharing.address},
        {invite ? "2. Scan the next" : "Code", invite ? "code here" : code}};
    for (unsigned i = 0; i < COUNT(lines); i++) {
        const int y = 16 + i * 28;
        draw_fitted(SIDE, y, lines[i][0], LIST_RIGHT - SIDE, c->muted);
        if (!i || invite) draw_fitted(SIDE, y + 12, lines[i][1], LIST_RIGHT - SIDE, c->ink);
        else draw_bright(y + 12, lines[i][1], i, c);
    }
    if (v->moving) draw_bar(SIDE + 32, 76, LIST_RIGHT - SIDE - 32, 5, v->percent * 10, c->select, c);
    else if (v->saved) {
        snprintf(text, sizeof(text), v->saved == 1 ? "1 added" : "%u added", v->saved);
        draw_right(LIST_RIGHT, 72, text, c->ink);
    }
    draw_hint("Tab network  Esc stop", c);
}

static void networks_open(void);

static void share_key(hal_key_t key) {
    if (key.code == KEY_BACK) {
        if (sharing.serving) ui_busy("Stopping...");
        ui_back();
    } else if (key.code == KEY_TAB || (key.code == KEY_ENTER && !sharing.view.stage)) networks_open();
    else if (key.code == KEY_ENTER && sharing.view.stage == STAGE_FAILED) share_show();
}

void share_open(void) {
    char books[PATH_CAP_MAX];
    books_path(books);
    if (!ui.sd_ok) return;
    if (!ui.settings.books[0] || !path_exists(books)) return ui_open(&welcome_screen);
    load_networks();
    if (saved.own) use_network(OWN_NAME, saved.own_password, true);
    else use_network(saved.known[0].name, saved.known[0].password, false);
    ui_open(&share_screen);
    if (!sharing.network.name[0]) networks_open();
}

// ---- Choosing a network ------------------------------------------------------

// The Cardputer's own, the ones in reach, and a last row to search again.
static struct {
    hal_network_t found[FOUND];
    unsigned count, cursor;
    bool search;
} networks;

static void networks_open(void) {
    networks.search = true;
    ui_open(&networks_screen);
}

static void networks_show(void) {
    if (!networks.search) return;
    networks.search = false;
    networks.count = 0;
    ui_busy("Looking for Wi-Fi networks...");
    networks.count = hal_wifi_scan(networks.found, FOUND);
    networks.cursor = networks.count ? 1 : 0;
    if (!networks.count) ui_toast("No network found");
}

static void networks_draw(const colors_t *c) {
    static const char *const strength[] = {"", "weak", "fair", "strong"};
    const unsigned count = networks.count + 2, first = first_row(networks.cursor, count, ROWS);
    draw_header("Wi-Fi network", NULL, c);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        const bool selected = i == networks.cursor;
        if (!i) draw_row(0, selected, ICON_HOME_FOLDER, "Make my own Wi-Fi", "no router", c);
        else if (i > networks.count) draw_row(i - first, selected, ICON_RESET, "Search again", "", c);
        else {
            const hal_network_t *n = &networks.found[i - 1];
            draw_row(i - first, selected, ICON_WIFI, n->name, known_network(n->name) ? "saved" : strength[n->strength & 3], c);
        }
    }
    draw_hint("Enter use  Esc back", c);
}

static void password_typed(const char *password) {
    use_network(networks.found[networks.cursor - 1].name, password, false);
    ui_back_to(&share_screen);
}

static void networks_key(hal_key_t key) {
    if (key.code == KEY_BACK) return ui_back();
    if (key.code != KEY_ENTER) {
        networks.cursor = moved_cursor(networks.cursor, networks.count + 2, key.code, ROWS);
        return;
    }
    if (networks.cursor > networks.count) {
        networks.search = true;
        return networks_show();
    }
    if (!networks.cursor) {
        if (!saved.own_password[0]) snprintf(saved.own_password, sizeof(saved.own_password), "%08u", (unsigned)(hal_dice() % 100000000));
        use_network(OWN_NAME, saved.own_password, true);
        return ui_back();
    }
    const hal_network_t *n = &networks.found[networks.cursor - 1];
    const network_t *known = known_network(n->name);
    const bool refused = sharing.view.stage == STAGE_FAILED && !strcmp(sharing.network.name, n->name);
    if (n->locked && (!known || refused)) {
        char title[64];
        snprintf(title, sizeof(title), "Wi-Fi: %s", n->name);
        return ask_password(title, password_typed);
    }
    use_network(n->name, known && n->locked ? known->password : "", false);
    ui_back();
}

const screen_t share_screen = {.show = share_show, .hide = share_hide, .draw = share_draw, .key = share_key, .tick = share_tick};
static const screen_t networks_screen = {.show = networks_show, .draw = networks_draw, .key = networks_key};
