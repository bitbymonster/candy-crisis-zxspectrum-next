/* The controls' keys (keys.h): their defaults, names, and candy.ini's text (from rainbowislands'
 * keys.c).  On the Next in the front end's bank (far.h), with config.c and the menus. */
#include "far.h" /* (first: the switchable banks) */
#include "keys.h"

#include <string.h>

static const uint8_t s_defaults[PLAYERS][KEY_CONTROLS][2] = {
    {
        {2 * 8 + 2, KEY_NONE}, /* E */
        {2 * 8 + 4, KEY_NONE}, /* T */
        {2 * 8 + 3, KEY_NONE}, /* R */
        {1 * 8 + 0, KEY_NONE}, /* A */
    },
    {
        {KEY_CUR_LEFT, KEY_NONE},
        {KEY_CUR_RIGHT, KEY_NONE},
        {KEY_CUR_UP, KEY_NONE},
        {KEY_CUR_DOWN, KEY_NONE},
    },
};

void keys_default(uint8_t player)
{
    memcpy(g_keys[player], s_defaults[player], sizeof(g_keys[0]));
    g_joystick[player] = player + 1;
}

void keys_init(void)
{
    keys_default(0);
    keys_default(1);
}

uint8_t keys_any(void)
{
    for (uint8_t c = 0; c < KEY_CODES; c++)
        if (c != KEY_BREAK && key_down(c))
            return c;
    return KEY_NONE;
}

uint8_t input_menu(void)
{
    uint8_t c = keys_held(0) | keys_held(1), j = g_joy[0] | g_joy[1], m = 0;
    if ((c & (1 << KEY_ROTATE)) || key_down(KEY_CUR_UP) || (j & 0x08))
        m |= M_UP;
    if ((c & (1 << KEY_DROP)) || key_down(KEY_CUR_DOWN) || (j & 0x04))
        m |= M_DOWN;
    if ((c & (1 << KEY_LEFT)) || key_down(KEY_CUR_LEFT) || (j & 0x02))
        m |= M_LEFT;
    if ((c & (1 << KEY_RIGHT)) || key_down(KEY_CUR_RIGHT) || (j & 0x01))
        m |= M_RIGHT;
    if (key_down(KEY_ENTER) || key_down(KEY_SPACE) || (j & 0x30))
        m |= M_SELECT;
    if (key_down(KEY_BREAK))
        m |= M_BACK;
    return m;
}

/* ---- names ---- */

static const char s_matrix[] = "\0ZXCVASDFGQWERT1234509876POIUY\0LKJH\0\0MNB";
static const char *const s_special[] = {
    "CAPS", "ENTER", "SPACE", "SYMB", /* matrix 0, 48, 56, 57 */
    "RIGHT", "LEFT", "DOWN", "UP", ".", ",", "\"", ";",
    "EXTEND", "CAPSLOCK", "GRAPH", "TRUE", "INV", "BREAK", "EDIT", "DELETE",
};

/* the name of code c (an unused code, or KEY_NONE: none) */
static const char *s_name(uint8_t c, char *one)
{
    if (c >= 64 && c < KEY_CODES)
        return s_special[4 + c - 64];
    if (c >= 64 || (c & 7) >= 5)
        return NULL;
    uint8_t i = (uint8_t)((c >> 3) * 5 + (c & 7));
    if (s_matrix[i]) {
        one[0] = s_matrix[i];
        one[1] = 0;
        return one;
    }
    return s_special[c == 0 ? 0 : c == 48 ? 1 : c == 56 ? 2 : 3];
}

uint8_t key_name(uint8_t code, char *out)
{
    char one[2];
    const char *n = s_name(code, one);
    uint8_t len = 0;
    if (n)
        while (n[len]) {
            out[len] = n[len];
            len++;
        }
    return len;
}

int PortKeyName(int which, char *out)
{
    /* (the original's order: left, right, drop, rotate) */
    static const uint8_t control[4] = {KEY_LEFT, KEY_RIGHT, KEY_DROP, KEY_ROTATE};
    return key_name(g_keys[0][control[which]][0], out);
}

/* the code named by len characters at p (any case), or KEY_NONE */
static uint8_t s_code(const char *p, uint8_t len)
{
    for (uint8_t c = 0; c < KEY_CODES; c++) {
        char one[2];
        const char *n = s_name(c, one);
        if (!n)
            continue;
        uint8_t i = 0;
        for (; i < len; i++) {
            char ch = p[i];
            if (ch >= 'a' && ch <= 'z')
                ch -= 'a' - 'A';
            if (ch != n[i])
                break;
        }
        if (i == len && !n[len])
            return c;
    }
    return KEY_NONE;
}

uint8_t keys_parse(uint8_t player, const char *val, uint8_t vlen)
{
    uint8_t keys[KEY_CONTROLS][2];
    const char *p = val, *end = val + vlen;
    for (uint8_t c = 0; c < KEY_CONTROLS; c++) {
        keys[c][1] = KEY_NONE;
        for (uint8_t k = 0; k < 2; k++) {
            /* (a comma or + can be a key's name: the first character is always one) */
            const char *n = p;
            if (p < end)
                p++;
            while (p < end && *p != ',' && *p != '+')
                p++;
            keys[c][k] = s_code(n, (uint8_t)(p - n));
            if (keys[c][k] == KEY_NONE || keys[c][k] == KEY_BREAK)
                return 0;
            if (p < end && *p == '+' && k == 0) {
                p++;
                continue;
            }
            break;
        }
        if (c < KEY_CONTROLS - 1) {
            if (p >= end || *p != ',')
                return 0;
            p++;
        }
    }
    if (p != end)
        return 0;
    memcpy(g_keys[player], keys, sizeof(keys));
    return 1;
}

uint16_t keys_text(char *out)
{
    char *o = out;
    for (uint8_t p = 0; p < PLAYERS; p++) {
        if (memcmp(g_keys[p], s_defaults[p], sizeof(g_keys[0]))) {
            memcpy(o, "keys", 4);
            o += 4;
            if (p)
                *o++ = '2';
            *o++ = '=';
            for (uint8_t c = 0; c < KEY_CONTROLS; c++) {
                if (c)
                    *o++ = ',';
                o += key_name(g_keys[p][c][0], o);
                if (g_keys[p][c][1] != KEY_NONE) {
                    *o++ = '+';
                    o += key_name(g_keys[p][c][1], o);
                }
            }
            *o++ = '\n';
        }
        if (g_joystick[p] != p + 1) {
            memcpy(o, "joystick", 8);
            o += 8;
            if (p)
                *o++ = '2';
            *o++ = '=';
            *o++ = (char)('0' + g_joystick[p]);
            *o++ = '\n';
        }
    }
    return (uint16_t)(o - out);
}
