// Picking a file from anywhere on the card, to add it to the user's pictures or sounds.
#include "picture.h"
#include "screens.h"
#include <stdlib.h>
#include <string.h>

enum { PEEK_W = 72, PEEK_H = 40 };
static struct {
    const file_kind_t *kind;
    char path[PATH_CAP_MAX];
    unsigned cursor;
    uint16_t *peek;                     // the selected picture, once nobody presses a key
    bool peeked;
} files;

static unsigned files_up(void) { return relative_path(files.path)[0] != 0; }        // 1 if there is a row ".."

static void forget_peek(void) {
    free(files.peek);
    files.peek = NULL;
    files.peeked = false;
}

static void files_show(void) {
    forget_peek();
    library_open(files.path, LIST_FOLDERS | files.kind->list, NULL);
    if (files.cursor >= library_count() + files_up()) files.cursor = 0;
}

static void files_hide(void) {
    forget_peek();
    library_close();
}

void files_open(const file_kind_t *kind) {
    files.kind = kind;
    if (!files.path[0] || !path_exists(files.path)) snprintf(files.path, sizeof(files.path), "%s", hal_sd_root());
    ui_open(&files_screen);
}

static void files_prepare(void) {
    const unsigned up = files_up(), first = first_row(files.cursor, library_count() + up, ROWS);
    for (unsigned i = first; i < first + ROWS && i < library_count() + up; i++) {
        entry_t *entry = i < up ? NULL : library_entry(i - up);
        char path[PATH_CAP_MAX];
        if (entry && !entry->folder && !entry->size && path_join(path, files.path, entry->name)) entry->size = path_size(path);
    }
}

static const entry_t *files_entry(void) {
    const unsigned up = files_up();
    return files.cursor < up || files.cursor - up >= library_count() ? NULL : library_entry(files.cursor - up);
}

static void files_idle(void) {
    const entry_t *entry = files_entry();
    char path[PATH_CAP_MAX];
    if (files.kind->list != LIST_PICTURES || files.peeked) return;
    if (!entry || entry->folder || !path_join(path, files.path, entry->name)) return;
    hal_trace("picture preview");
    files.peek = picture_look(path, PEEK_W, PEEK_H);
    files.peeked = ui.dirty = true;
}

static void size_text(char out[16], uint32_t bytes) {
    if (bytes < 1000 * 1024) snprintf(out, 16, "%u KB", (unsigned)(bytes / 1024 + 1));
    else snprintf(out, 16, "%u.%u MB", (unsigned)(bytes >> 20), (unsigned)((bytes >> 10 & 1023) * 10 >> 10));
}

static void files_draw(const colors_t *c) {
    const unsigned up = files_up(), count = library_count() + up, first = first_row(files.cursor, count, ROWS);
    char title[PATH_CAP_MAX + 32];
    snprintf(title, sizeof(title), "%s: SD card%s", files.kind->title, relative_path(files.path));
    draw_header(title, NULL, c);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        const entry_t *entry = i < up ? NULL : library_entry(i - up);
        const bool file = entry && !entry->folder;
        const int y = LIST_TOP + (i - first) * ROW_H;
        char right[16] = "";
        if (file) size_text(right, entry->size);
        if (i == files.cursor) gfx_fill(3, y - 1, 153, ROW_H - 1, c->select);
        gfx_icon(LIST_LEFT, y, file ? files.kind->icon : ICON_FOLDER, 1, c->ink);
        (i == files.cursor ? draw_rolling : draw_fitted)(LIST_LEFT + ICON_GAP, y, entry ? entry->name : ".. up", 122 - gfx_width(right, strlen(right), 100), c->ink);
        draw_right(152, y, right, c->muted);
    }
    const entry_t *entry = files_entry();
    if (entry && !entry->folder && files.kind->list == LIST_PICTURES) {
        gfx_box(161, 19, PEEK_W + 2, PEEK_H + 2, c->muted);
        if (files.peek) draw_pixels(162, 20, PEEK_W, PEEK_H, files.peek);
        else draw_middle(198, 34, files.peeked ? "No preview" : "...", c->muted);
    }
    gfx_text(162, 68, files.kind->note[0], c->muted, 100);
    gfx_text(162, 81, files.kind->note[1], c->muted, 100);
    draw_hint(entry && !entry->folder ? "Enter add  Esc back" : "Enter open  Esc back", c);
}

static void files_go(const char *path, const char *select) {
    snprintf(files.path, sizeof(files.path), "%s", path);
    files.cursor = 0;
    files_show();
    const int found = select ? library_find(select) : -1;
    if (found >= 0) files.cursor = found + files_up();
}

static void files_leave(void) {
    char left[PATH_CAP_MAX], parent[PATH_CAP_MAX];
    strcpy(left, files.path);
    strcpy(parent, files.path);
    path_parent(parent);
    files_go(parent, path_name(left));
}

static void files_key(hal_key_t key) {
    const entry_t *entry = files_entry();
    const bool enter = key.code == KEY_ENTER;
    char path[PATH_CAP_MAX];
    ui.dirty = true;
    if (key.code == KEY_BACK) return ui_back();
    if (files_up() && (key.code == KEY_LEFT || (enter && !entry))) return files_leave();
    if (entry && (enter || (key.code == KEY_RIGHT && entry->folder))) {
        if (!path_join(path, files.path, entry->name)) return ui_toast("That path is too long");
        if (entry->folder) return files_go(path, NULL);
        if (strlen(entry->name) >= ADDED_NAME) return ui_toast("Its file name is too long");
        char name[ADDED_NAME];
        strcpy(name, entry->name);
        ui_busy("Preparing...");
        if (!files.kind->add(path, name)) return ui_toast(files.kind->refused);
        files.kind->added(name);
        ui_back();
        return ui_toast("Added. Enter to use it");
    }
    if (key.code != KEY_UP && key.code != KEY_DOWN) return;
    const unsigned old = files.cursor;
    files.cursor = moved_cursor(files.cursor, library_count() + files_up(), key.code, 1);
    if (files.cursor != old) forget_peek();
}

const screen_t files_screen = {.show = files_show, .hide = files_hide, .prepare = files_prepare,
                               .draw = files_draw, .key = files_key, .idle = files_idle};
