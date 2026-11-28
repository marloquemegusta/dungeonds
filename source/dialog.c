#include "dialog.h"
#include "sfx.h"
#include <string.h>

static int s_active;
static const char *s_name;
static const char *const *s_lines;
static int s_n, s_line;
static int s_total;        // bytes of the current line
static int s_shown;        // bytes shown so far (always on a character boundary)
static int s_letters;      // letters (not spaces) shown in the current line, for the pip
static int s_timer;        // frames since the last letter
static int s_grace;        // frames left in which A is ignored
static char s_buf[(DIALOG_MAX_CHARS + 2) * 2];

// Scenario mailbox (read by offset): 0 box open, 1 line index, 2 bytes shown, 3 line whole, 4 pips played (mod 256), 5 times opened (mod 256)
volatile uint8_t g_dialog_dbg[8];
static void dbg_sync(void) {
    g_dialog_dbg[0] = (uint8_t)s_active;
    g_dialog_dbg[1] = (uint8_t)s_line;
    g_dialog_dbg[2] = (uint8_t)s_shown;
    g_dialog_dbg[3] = (uint8_t)(s_active && s_shown >= s_total);
}

static void open_line(int i) {
    s_line = i;
    s_total = (int)strlen(s_lines[i]);
    if (s_total > (int)sizeof(s_buf) - 1) s_total = (int)sizeof(s_buf) - 1;
    s_shown = 0;
    s_letters = 0;
    s_timer = 0;
    s_buf[0] = 0;
}

static void sync_buf(void) {
    memcpy(s_buf, s_lines[s_line], (size_t)s_shown);
    s_buf[s_shown] = 0;
}

// Shows the next character (and the spaces right after it: they cost no time); pip = 1 plays the pip when due.
static void reveal_one(int pip) {
    if (s_shown >= s_total) return;
    s_shown++;
    while (s_shown < s_total && ((unsigned char)s_lines[s_line][s_shown] & 0xC0) == 0x80) s_shown++;   // rest of a UTF-8 letter
    const char c = s_lines[s_line][s_shown - 1];
    if (c != ' ') {
        s_letters++;
        if (pip && s_letters % DIALOG_PIP_EVERY == 0) { sfx_play(SND_DIALOG_PIP, -1); g_dialog_dbg[4]++; }
    }
    while (s_shown < s_total && s_lines[s_line][s_shown] == ' ') s_shown++;
    sync_buf();
}

void dialog_start(const char *name, const char *const *lines, int n) {
    if (!lines || n < 1) return;
    s_name = name ? name : "";
    s_lines = lines;
    s_n = n;
    s_active = 1;
    s_grace = DIALOG_INPUT_GRACE;
    open_line(0);
    g_dialog_dbg[5]++;
    dbg_sync();
}

int dialog_active(void) { return s_active; }

void dialog_cancel(void) { s_active = 0; dbg_sync(); }

void dialog_update(int a_pressed) {
    if (!s_active) return;
    if (s_grace > 0) { s_grace--; a_pressed = 0; }
    const int was_full = s_shown >= s_total;
    if (!was_full && ++s_timer >= DIALOG_LETTER_FRAMES) {
        s_timer = 0;
        reveal_one(1);
    }
    if (a_pressed) {
        if (!was_full) {                              // half shown: A completes the line (no pips for the rest)
            while (s_shown < s_total) reveal_one(0);
        } else if (s_line + 1 < s_n) {
            open_line(s_line + 1);
        } else {
            s_active = 0;
        }
    }
    dbg_sync();
}

const char *dialog_name(void) { return s_active ? s_name : ""; }
const char *dialog_text(void) { return s_active ? s_buf : ""; }
int dialog_line_done(void) { return s_active && s_shown >= s_total; }
