/* The player's settings (config.h): the file read and written, and its text (from rainbowislands'
 * config.c).  On the Next in the front end's bank (far.h), its globals too (meson.build: --bss). */
#include "far.h" /* (first: the switchable banks) */
#include "config.h"

#include <string.h>

#include "keys.h"
#include "main.h"    /* (src/game: PortFormatInt) */
#include "hiscore.h"
#include "dev.h"

#ifdef __Z88DK_ZXNEXT__
#include "pack.h"
#else
#include <stdio.h>
#endif

/* The file's text, read and then written (on the Next above 0x4000, as the calls need: in this
 * bank) */
#define NEW_TEXT (KEYS_TEXT + 12 + 10 * HISCORE_LINE + COMBO_LINE) /* (and "force_hz=60\n", the scores, the combo) */
#define HISCORE_LINE (8 + 11 + 1 + kNameLength) /* ("hiscore=", a score, a space, the name, '\n') */
#define COMBO_LINE (6 + 9 + 8 * 4 + 1 + kGridAcross * kGridDown + 1 + kNameLength) /* ("combo=", ...) */
static char s_text[CONFIG_MAX + 1 + NEW_TEXT];

#ifdef __Z88DK_ZXNEXT__
/* ---- NextZXOS's esxDOS API: RST 8 and a call number, made through pack_call (the ROM in) ---- */
#define MODE_READ 0x01      /* (an existing file) */
#define MODE_WRITE_NEW 0x0e /* write, the file created or emptied */

static const char *s_name;
static void *s_buf;
static uint16_t s_len, s_done;
static uint8_t s_mode, s_handle, s_op;

/* F_OPEN; then, if opened, F_READ or F_WRITE (s_op) of s_len bytes at s_buf (s_done: the bytes
 * done, 0 on an error), and F_CLOSE */
static void s_file(void) __naked
{
    __asm
        push ix
        ld hl, 0
        ld (_s_done), hl
        ld ix, (_s_name)
        ld a, (_s_mode)
        ld b, a
        ld a, 0x2a          ; the default drive
        rst 8
        .db 0x9a            ; F_OPEN
        jr c, file_end
        ld (_s_handle), a
        ld a, (_s_op)
        ld (file_op), a
        ld a, (_s_handle)
        ld ix, (_s_buf)
        ld bc, (_s_len)
        rst 8
    file_op:
        .db 0x9d            ; (F_READ or F_WRITE, written above)
        jr c, file_close
        ld (_s_done), bc
    file_close:
        ld a, (_s_handle)
        rst 8
        .db 0x9b            ; F_CLOSE
    file_end:
        pop ix
        ret
    __endasm;
}

static uint16_t s_call(uint8_t mode, uint8_t op, void *buf, uint16_t n)
{
    s_name = CONFIG_FILE;
    s_mode = mode;
    s_op = op;
    s_buf = buf;
    s_len = n;
    pack_call(s_file);
    return s_done;
}
#endif

/* the file's text into buf (at most max bytes): its length, 0 if there is none */
static uint16_t s_read(char *buf, uint16_t max)
{
#ifdef __Z88DK_ZXNEXT__
    return s_call(MODE_READ, 0x9d, buf, max);
#else
    FILE *f = fopen(CONFIG_FILE, "rb");
    if (!f)
        return 0;
    uint16_t n = (uint16_t)fread(buf, 1, max, f);
    fclose(f);
    return n;
#endif
}

/* n bytes of text as the whole file: 1 if written */
static uint8_t s_write(const char *text, uint16_t n)
{
#ifdef __Z88DK_ZXNEXT__
    return s_call(MODE_WRITE_NEW, 0x9e, (void *)text, n) == n;
#else
    FILE *f = fopen(CONFIG_FILE, "wb");
    if (!f)
        return 0;
    uint8_t ok = fwrite(text, 1, n, f) == n;
    return fclose(f) == 0 && ok;
#endif
}

/* ---- the text ---- */

static uint8_t s_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

/* a key, case aside */
static uint8_t s_is(const char *key, uint8_t len, const char *name)
{
    for (uint8_t i = 0; i < len; i++, name++) {
        char c = key[i];
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if (c != *name)
            return 0;
    }
    return !*name;
}

/* The line from p (to the end of the text or a newline): where the next starts, and its key
 * and value if it has them (else klen 0) */
static const char *s_line(const char *p, const char *end, const char **key, uint8_t *klen,
                          const char **val, uint8_t *vlen)
{
    const char *line = p;
    while (p < end && *p != '\n')
        p++;
    const char *eol = p;
    if (p < end)
        p++;
    *klen = 0;
    while (line < eol && s_space(*line))
        line++;
    if (line == eol || *line == ';' || *line == '#')
        return p;
    const char *eq = line;
    while (eq < eol && *eq != '=')
        eq++;
    if (eq == eol || eq - line > 255 || eol - eq > 256)
        return p;
    const char *kend = eq, *v = eq + 1, *vend = eol;
    while (kend > line && s_space(kend[-1]))
        kend--;
    while (v < vend && s_space(*v))
        v++;
    while (vend > v && s_space(vend[-1]))
        vend--;
    *key = line;
    *klen = (uint8_t)(kend - line);
    *val = v;
    *vlen = (uint8_t)(vend - v);
    return p;
}

/* the keys: those the menus write (config_save) */
enum { K_KEYS, K_KEYS2, K_JOYSTICK, K_JOYSTICK2, K_FORCE_HZ, K_HISCORE, K_COMBO, K_COUNT };
static const char *const s_keys[K_COUNT] = {"keys", "keys2", "joystick", "joystick2", "force_hz", "hiscore",
                                            "combo"};

static uint8_t s_hiscores; /* (config_load: the hiscore lines read) */

/* a hiscore line's value, "SCORE NAME", as the next high score (the name in capitals, at most
 * kNameLength - 1 characters; the score's digits at most 9) */
static void s_hiscore(const char *val, uint8_t vlen)
{
    HighScore h;
    const char *end = val + vlen;
    uint8_t n = 0;
    if (s_hiscores >= 10)
        return;
    memset(&h, 0, sizeof(h));
    while (val < end && *val >= '0' && *val <= '9' && n++ < 9)
        h.score = h.score * 10 + (*val++ - '0');
    if (!n || val == end || *val != ' ')
        return;
    while (val < end && *val == ' ')
        val++;
    for (n = 0; val < end && n < kNameLength - 1; n++, val++)
        h.name[n] = *val >= 'a' && *val <= 'z' ? *val - ('a' - 'A') : *val;
    PortSetHiscore(s_hiscores++, &h);
}

/* the best combo's fields after its points, in the line's order */
#define COMBO_FIELDS 8

/* a combo line's value, "VALUE A B M G LV X R PLAYER GRID NAME": the numbers in decimal, the
 * grid's cells a hex digit each, a column at a time (hiscore.h Combo's order), the name as a
 * high score's.  Anything amiss, and the line is skipped (hiscore.c ShowBestCombo checks the
 * level). */
static void s_combo(const char *val, uint8_t vlen)
{
    Combo c;
    const char *end = val + vlen;
    signed char *f = &c.a;
    uint8_t n, i;
    memset(&c, 0, sizeof(c));
    for (i = 0; i <= COMBO_FIELDS; i++) {
        long v = 0;
        for (n = 0; val < end && *val >= '0' && *val <= '9' && n < 9; n++)
            v = v * 10 + (*val++ - '0');
        if (!n || val == end || *val != ' ' || (i && v > 127))
            return;
        val++;
        if (i)
            f[i - 1] = (signed char)v;
        else
            c.value = v;
    }
    for (i = 0; i < kGridAcross * kGridDown; i++, val++) {
        char h = val < end ? *val : 0;
        n = h >= '0' && h <= '9' ? h - '0' : h >= 'A' && h <= 'F' ? h - 'A' + 10 : 0xff;
        if (n > kSun)
            return;
        c.grid[0][i] = (signed char)n;
    }
    if (val == end || *val != ' ')
        return;
    val++;
    for (n = 0; val < end && n < kNameLength - 1; n++, val++)
        c.name[n] = *val >= 'a' && *val <= 'z' ? *val - ('a' - 'A') : *val;
    PortSetCombo(&c);
}

/* a line's key: K_*, else K_COUNT */
static uint8_t s_key(const char *key, uint8_t klen)
{
    uint8_t k = 0;
    while (k < K_COUNT && !s_is(key, klen, s_keys[k]))
        k++;
    return k;
}

static void s_setting(const char *key, uint8_t klen, const char *val, uint8_t vlen)
{
    uint8_t k = s_key(key, klen);
    char c = vlen == 1 ? *val : 0; /* (a one-character value, else 0) */
    switch (k) {
    case K_KEYS:
    case K_KEYS2:
        keys_parse(k - K_KEYS, val, vlen);
        break;
    case K_JOYSTICK:
    case K_JOYSTICK2:
        if (c >= '0' && c <= '2')
            g_joystick[k - K_JOYSTICK] = (uint8_t)(c - '0');
        break;
    case K_FORCE_HZ:
        if (vlen == 2 && val[1] == '0' && (val[0] == '5' || val[0] == '6'))
            g_force_hz = val[0] == '5' ? 50 : 60;
        else if (c == '0')
            g_force_hz = 0;
        break;
    case K_HISCORE:
        s_hiscore(val, vlen);
        break;
    case K_COMBO:
        s_combo(val, vlen);
        break;
    }
}

uint8_t g_dev_level, g_dev_ending;

#if CC_DEV
/* a development build's test setting: nonzero if key is one.  (Not in s_keys: config_save keeps
 * their lines as they are) */
static uint8_t s_dev(const char *key, uint8_t klen, const char *val, uint8_t vlen)
{
    uint8_t n = 0;
    for (uint8_t i = 0; i < vlen && val[i] >= '0' && val[i] <= '9'; i++)
        n = (uint8_t)(n * 10 + (val[i] - '0'));
    if (klen == 5 && s_is(key, 5, "level")) {
        g_dev_level = n >= 1 && n <= 12 ? n : 0;
        return 1;
    }
    if (klen == 6 && s_is(key, 6, "ending")) {
        g_dev_ending = n != 0;
        return 1;
    }
    return 0;
}
#endif

void config_load(void)
{
    keys_init();
    g_force_hz = 0;
    s_hiscores = 0;
    uint16_t n = s_read(s_text, CONFIG_MAX);
    const char *p = s_text, *end = s_text + n, *key, *val;
    uint8_t klen, vlen;
    while (p < end) {
        p = s_line(p, end, &key, &klen, &val, &vlen);
#if CC_DEV
        if (klen && s_dev(key, klen, val, vlen))
            continue;
#endif
        if (klen)
            s_setting(key, klen, val, vlen);
    }
}

uint8_t config_save(void)
{
    uint16_t n = s_read(s_text, CONFIG_MAX + 1);
    if (n > CONFIG_MAX) /* (not all of it was read: it would be cut short) */
        return 0;
    /* every line but ours, then their new values */
    char *o = s_text;
    const char *p = s_text, *end = s_text + n, *key, *val;
    uint8_t klen, vlen;
    while (p < end) {
        const char *line = p;
        p = s_line(p, end, &key, &klen, &val, &vlen);
        if (klen && s_key(key, klen) < K_COUNT)
            continue;
        while (line < p)
            *o++ = *line++;
    }
    if (o > s_text && o[-1] != '\n')
        *o++ = '\n';
    o += keys_text(o);
    if (g_force_hz) {
        memcpy(o, "force_hz=", 9);
        o[9] = (char)('0' + g_force_hz / 10);
        o[10] = '0';
        o[11] = '\n';
        o += 12;
    }
    /* (the high scores, once they are not the original's) */
    HighScore h;
    for (uint8_t i = 0; i < 10 && PortGetHiscore(i, &h); i++) {
        memcpy(o, "hiscore=", 8);
        o = PortFormatInt(o + 8, h.score);
        *o++ = ' ';
        for (const char *c = h.name; *c && c < h.name + kNameLength; c++)
            *o++ = *c;
        *o++ = '\n';
    }
    /* (the best combo, once it is not the original's) */
    Combo c;
    if (PortGetCombo(&c)) {
        memcpy(o, "combo=", 6);
        o = PortFormatInt(o + 6, c.value);
        for (const signed char *f = &c.a; f < &c.a + COMBO_FIELDS; f++) {
            *o++ = ' ';
            o = PortFormatInt(o, *f);
        }
        *o++ = ' ';
        for (uint8_t i = 0; i < kGridAcross * kGridDown; i++) {
            uint8_t v = (uint8_t)c.grid[0][i];
            *o++ = (char)(v < 10 ? '0' + v : 'A' - 10 + v);
        }
        *o++ = ' ';
        for (const char *t = c.name; *t && t < c.name + kNameLength; t++)
            *o++ = *t;
        *o++ = '\n';
    }
    return s_write(s_text, (uint16_t)(o - s_text));
}
