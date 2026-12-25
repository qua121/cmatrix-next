/*
    cmatrix.c - the falling characters of "The Matrix" in a terminal

    Copyright (C) 1999-2017 Chris Allegretta
    Copyright (C) 2017-2023 Abishek V Ashok
    Copyright (C) 2026 The cmatrix-next contributors

    This file is part of cmatrix.

    cmatrix is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    cmatrix is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with cmatrix. If not, see <http://www.gnu.org/licenses/>.

    This program talks to the terminal with escape sequences only. It needs
    nothing but a C99 compiler and a POSIX system:

        cc -O2 -o cmatrix cmatrix.c
*/

#define _DEFAULT_SOURCE
#define _BSD_SOURCE
#define _DARWIN_C_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#ifndef VERSION
#define VERSION "3.0.0"
#endif

typedef struct { uint8_t r, g, b; } Rgb;

/* ---- options ----------------------------------------------------------- */

enum { MAX_COLORS = 16, MAX_CHARS = 512, LEVELS = 16 };

static struct {
    bool async, old_scroll, screensaver, lock, rainbow, lambda, changes, film;
    int bold;                   /* 0 none, 1 some, 2 all */
    int delay;                  /* 0 - 10, in hundredths of a second */
    long frames;                /* stop after this many, 0 is never */
    Rgb colors[MAX_COLORS];     /* each column gets one of these */
    int color_count;
    int named;                  /* the classic color 0 - 7, or -1 */
    uint32_t chars[MAX_CHARS];
    int char_count;
    const char *message;
} opt = { .delay = 4, .color_count = 1, .colors = {{0, 205, 0}}, .named = 2 };

static const struct { const char *name; Rgb rgb; } NAMES[8] = {
    {"black", {0, 0, 0}},     {"red", {205, 0, 0}},      {"green", {0, 205, 0}},
    {"yellow", {205, 205, 0}}, {"blue", {60, 90, 255}},  {"magenta", {205, 0, 205}},
    {"cyan", {0, 205, 205}},  {"white", {229, 229, 229}},
};

/* ---- random numbers ---------------------------------------------------- */

static uint64_t random_state;

/* xorshift64*: the same numbers on every system for the same --seed */
static uint32_t random_bits(void) {
    random_state ^= random_state >> 12;
    random_state ^= random_state << 25;
    random_state ^= random_state >> 27;
    return (uint32_t)((random_state * 2685821657736338717ULL) >> 32);
}

/* 0 <= result < n */
static int below(int n) { return n > 1 ? (int)(random_bits() % (uint32_t)n) : 0; }
static float unit(void) { return (float)random_bits() / 4294967296.0f; }

/* ---- characters -------------------------------------------------------- */

/* Reads one character of a UTF-8 string and moves on. */
static uint32_t next_char(const char **text) {
    const unsigned char *s = (const unsigned char *)*text;
    int extra = *s >= 0xf0 ? 3 : *s >= 0xe0 ? 2 : *s >= 0xc0 ? 1 : 0;
    uint32_t c = extra == 3 ? *s & 0x07 : extra == 2 ? *s & 0x0f : extra == 1 ? *s & 0x1f : *s;
    s++;
    while (extra-- > 0 && (*s & 0xc0) == 0x80) c = c << 6 | (*s++ & 0x3f);
    *text = (const char *)s;
    return c;
}

static int encode(uint32_t c, char *out) {
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xc0 | c >> 6); out[1] = (char)(0x80 | (c & 0x3f)); return 2; }
    if (c < 0x10000) {
        out[0] = (char)(0xe0 | c >> 12); out[1] = (char)(0x80 | (c >> 6 & 0x3f)); out[2] = (char)(0x80 | (c & 0x3f));
        return 3;
    }
    out[0] = (char)(0xf0 | c >> 18); out[1] = (char)(0x80 | (c >> 12 & 0x3f));
    out[2] = (char)(0x80 | (c >> 6 & 0x3f)); out[3] = (char)(0x80 | (c & 0x3f));
    return 4;
}

/* The number of columns a character takes: East Asian characters and emoji take
   two. Streams are two columns apart, so there is always room for them. */
static int width_of(uint32_t c) {
    static const uint32_t wide[][2] = {
        {0x1100, 0x115f}, {0x2e80, 0x303e}, {0x3041, 0x33ff}, {0x3400, 0x4dbf}, {0x4e00, 0x9fff},
        {0xa000, 0xa4cf}, {0xac00, 0xd7a3}, {0xf900, 0xfaff}, {0xfe30, 0xfe6f}, {0xff00, 0xff60},
        {0xffe0, 0xffe6}, {0x1f300, 0x1f64f}, {0x1f680, 0x1f6ff}, {0x1f900, 0x1f9ff}, {0x20000, 0x3fffd},
    };
    if (c < 0x20 || (c >= 0x7f && c < 0xa0) || (c >= 0x300 && c < 0x370) || (c >= 0x200b && c <= 0x200f) ||
        (c >= 0xfe00 && c <= 0xfe0f))
        return 0;
    for (size_t i = 0; i < sizeof wide / sizeof *wide; i++)
        if (c >= wide[i][0] && c <= wide[i][1]) return 2;
    return 1;
}

static int text_width(const char *text) {
    int width = 0;
    while (*text && *text != '\n') width += width_of(next_char(&text));
    return width;
}

static void add_chars(uint32_t first, uint32_t last) {
    for (; first <= last && opt.char_count < MAX_CHARS; first++) opt.chars[opt.char_count++] = first;
}

static void use_ascii(void) { opt.char_count = 0; add_chars(33, 122); }

/* Half-width katakana, digits and a few signs, as in the film. */
static void use_katakana(void) {
    const char *signs = "0123456789:.=*+-<>|\"";
    opt.char_count = 0;
    add_chars(0xff66, 0xff9d);
    while (*signs) add_chars((uint32_t)*signs, (uint32_t)*signs), signs++;
}

static bool use_custom(const char *text) {
    opt.char_count = 0;
    while (*text) {
        uint32_t c = next_char(&text);
        if (width_of(c) > 0 && c != ' ') add_chars(c, c);
    }
    return opt.char_count > 0;
}

static uint32_t random_char(void) { return opt.chars[below(opt.char_count)]; }

/* ---- the terminal ------------------------------------------------------ */

typedef struct {
    uint32_t c;                 /* 0 is empty */
    uint8_t level;              /* brightness, LEVELS is the white head */
    uint8_t color;              /* index of a color, or of the rainbow */
    bool bold;
} Cell;

enum { RAINBOW = MAX_COLORS, RAINBOW_COLORS = 24 };

static int tty_in = STDIN_FILENO, tty_out = STDOUT_FILENO;
static int rows = 24, cols = 80;
static Cell *screen, *shown;    /* what should be there, and what is there */
static int color_mode;          /* 8, 256 or 24 (bit) */
static struct termios saved_termios;
static bool terminal_ready;
static volatile sig_atomic_t caught;

static char *out;
static size_t out_size, out_used;

static void put(const char *data, size_t n) {
    if (out_used + n > out_size) {
        out_size = (out_used + n) * 2;
        out = realloc(out, out_size);
        if (!out) abort();
    }
    memcpy(out + out_used, data, n);
    out_used += n;
}

static void putf(const char *format, ...) {
    char text[64];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(text, sizeof text, format, args);
    va_end(args);
    if (n > 0) put(text, (size_t)n < sizeof text ? (size_t)n : sizeof text - 1);
}

/* Returns false when the terminal is gone. */
static bool flush(void) {
    size_t done = 0;
    while (done < out_used) {
        ssize_t n = write(tty_out, out + done, out_used - done);
        if (n > 0) done += (size_t)n;
        else if (n < 0 && errno == EAGAIN) poll(&(struct pollfd){tty_out, POLLOUT, 0}, 1, 100);
        else if (n < 0 && errno != EINTR) return false;
        if (caught == SIGTERM || caught == SIGHUP) break;
    }
    out_used = 0;
    return true;
}

static void enter_screen(void) {
    struct termios raw;
    if (tcgetattr(tty_in, &saved_termios) == 0) {
        raw = saved_termios;
        raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        tcsetattr(tty_in, TCSANOW, &raw);
    }
    terminal_ready = true;
    putf("\033[?1049h\033[?25l\033[0m\033[2J");     /* other screen, no cursor, clear */
    flush();
}

static void leave_screen(void) {
    if (!terminal_ready) return;
    terminal_ready = false;
    out_used = 0;
    putf("\033[0m\033[2J\033[?25h\033[?1049l");
    flush();
    tcsetattr(tty_in, TCSAFLUSH, &saved_termios);
}

static void die(const char *format, ...) {
    va_list args;
    leave_screen();
    fputs("cmatrix: ", stderr);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}

static void *allocate(size_t count, size_t size) {
    void *p = calloc(count ? count : 1, size);
    if (!p) die("out of memory");
    return p;
}

static void on_signal(int number) { caught = number; }

static int detect_color_mode(void) {
    const char *color = getenv("COLORTERM"), *term = getenv("TERM");
    if (color && (strstr(color, "truecolor") || strstr(color, "24bit"))) return 24;
    if (term && (strstr(term, "direct") || strstr(term, "kitty") || strstr(term, "ghostty"))) return 24;
    if (term && strstr(term, "256color")) return 256;
    return 8;
}

static Rgb rainbow(int i) {
    static const uint8_t wave[7] = {255, 255, 0, 0, 0, 255, 255};
    float hue = (float)(i % RAINBOW_COLORS) * 6 / RAINBOW_COLORS;
    float channel[3];
    for (int k = 0; k < 3; k++) {
        float h = hue + (k == 0 ? 0 : k == 1 ? 4 : 2);
        while (h >= 6) h -= 6;
        int n = (int)h;
        channel[k] = wave[n] + (wave[n + 1] - wave[n]) * (h - n);
    }
    return (Rgb){(uint8_t)channel[0], (uint8_t)channel[1], (uint8_t)channel[2]};
}

/* The entry of the 256 color palette that is closest. */
static int palette256(Rgb c) {
    static const int steps[6] = {0, 95, 135, 175, 215, 255};
    int part[3] = {c.r, c.g, c.b}, index[3];
    for (int k = 0; k < 3; k++) {
        index[k] = 0;
        for (int i = 1; i < 6; i++)
            if (abs(steps[i] - part[k]) < abs(steps[index[k]] - part[k])) index[k] = i;
    }
    return 16 + 36 * index[0] + 6 * index[1] + index[2];
}

static int palette8(Rgb c) {
    int most = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
    return (c.r * 2 > most) | (c.g * 2 > most) << 1 | (c.b * 2 > most) << 2;
}

/* Writes the sequence that sets the color of a cell. */
static void put_style(const Cell *cell) {
    bool head = cell->level >= LEVELS;
    const char *bold = cell->bold ? ";1" : "";
    if (!opt.film && head) { putf("\033[0%s;37m", bold); return; }
    if (!opt.film && opt.named >= 0 && cell->color < MAX_COLORS) { putf("\033[0%s;%dm", bold, 30 + opt.named); return; }

    Rgb c = cell->color >= RAINBOW ? rainbow(cell->color - RAINBOW) : opt.colors[cell->color];
    if (opt.film && opt.named == 2 && cell->color < RAINBOW) c = (Rgb){0, 255, 70};    /* the green of the film */
    if (color_mode == 8) {
        int base = palette8(c);
        if (head) putf("\033[0;1;37m");
        else if (opt.film) putf("\033[0;%s%dm", cell->level > 10 ? "1;" : cell->level < 5 ? "2;" : "", 30 + base);
        else putf("\033[0%s;%dm", bold, 30 + base);
        return;
    }
    float light = opt.film ? 0.1f + 0.9f * (float)cell->level / (LEVELS - 1) : 1;
    float white = head ? 0.78f : 0;
    if (head) light = 1;
    c.r = (uint8_t)(c.r * light * (1 - white) + 255 * white);
    c.g = (uint8_t)(c.g * light * (1 - white) + 255 * white);
    c.b = (uint8_t)(c.b * light * (1 - white) + 255 * white);
    if (color_mode == 256) putf("\033[0%s;38;5;%dm", bold, palette256(c));
    else putf("\033[0%s;38;2;%d;%d;%dm", bold, c.r, c.g, c.b);
}

/* Sends the cells that have changed. */
static bool draw(void) {
    int at_row = -1, at_col = -1;
    Cell style = {0, 255, 255, false};
    char text[4];

    putf("\033[?2026h");        /* show the frame at once, if the terminal can */
    for (int row = 0; row < rows; row++) {
        for (int col = 0; col < cols; col++) {
            Cell *want = &screen[row * cols + col], *have = &shown[row * cols + col];
            if (memcmp(want, have, sizeof *want) == 0) continue;
            int width = want->c ? width_of(want->c) : 1;
            if (width == 2 && col + 1 >= cols) { *have = *want; continue; }
            if (row != at_row || col != at_col) putf("\033[%d;%dH", row + 1, col + 1);
            if (want->c && (want->level != style.level || want->color != style.color || want->bold != style.bold)) {
                put_style(want);
                style = *want;
            }
            put(text, want->c ? (size_t)encode(want->c, text) : (text[0] = ' ', (size_t)1));
            /* the second half of a wide character that was here */
            if (width == 1 && have->c && width_of(have->c) == 2 && col + 1 < cols) {
                memset(&shown[row * cols + col + 1], 0xff, sizeof(Cell));
            }
            *have = *want;
            at_row = row;
            at_col = col + width;
        }
    }
    putf("\033[?2026l");
    return flush();
}

static void set(int row, int col, uint32_t c, int level, int color, bool bold) {
    Cell *cell = &screen[row * cols + col];
    memset(cell, 0, sizeof *cell);      /* the padding is compared, too */
    if (!c) return;
    cell->c = c;
    cell->level = (uint8_t)level;
    cell->color = (uint8_t)color;
    cell->bold = bold;
}

/* ---- the classic rain -------------------------------------------------- */

enum { EMPTY = 0, PIPE = 1, AMP = 2 };  /* others are characters */

static struct {
    uint32_t *c;                /* (rows + 1) * cols */
    bool *head;
    int *length, *spaces, *speed, *color;
} rain;

#define RAIN(row, col) rain.c[(row) * cols + (col)]
#define HEAD(row, col) rain.head[(row) * cols + (col)]

static void start_rain(void) {
    free(rain.c); free(rain.head); free(rain.length); free(rain.spaces); free(rain.speed); free(rain.color);
    size_t cells = (size_t)(rows + 1) * (size_t)cols;
    rain.c = allocate(cells, sizeof *rain.c);
    rain.head = allocate(cells, sizeof *rain.head);
    rain.length = allocate((size_t)cols, sizeof(int));
    rain.spaces = allocate((size_t)cols, sizeof(int));
    rain.speed = allocate((size_t)cols, sizeof(int));
    rain.color = allocate((size_t)cols, sizeof(int));
    for (int col = 0; col < cols; col += 2) {
        rain.spaces[col] = below(rows) + 1;
        rain.length[col] = below(rows - 3) + 3;
        rain.speed[col] = below(3) + 1;
        rain.color[col] = below(opt.color_count);
    }
}

static void scroll_old_style(int col) {
    for (int row = rows - 1; row >= 1; row--) RAIN(row, col) = RAIN(row - 1, col);
    uint32_t above = RAIN(1, col);
    if (above == AMP) {
        RAIN(0, col) = PIPE;
    } else if (above == EMPTY) {
        if (rain.spaces[col] > 0) {
            RAIN(0, col) = EMPTY;
            rain.spaces[col]--;
        } else {
            RAIN(0, col) = below(3) == 1 ? AMP : random_char();
            rain.spaces[col] = below(rows) + 1;
        }
    } else if (above != PIPE && below(opt.char_count + 8) >= opt.char_count) {
        RAIN(0, col) = EMPTY;
    } else {
        RAIN(0, col) = random_char();
    }
}

/* Row 0 is above the screen. Streams grow at their lower end, and lose their
   upper end when they have reached their length. */
static void scroll_new_style(int col) {
    if (RAIN(0, col) == EMPTY && RAIN(1, col) == EMPTY) {
        if (rain.spaces[col] > 0) {
            rain.spaces[col]--;
        } else {
            rain.length[col] = below(rows - 3) + 3;
            RAIN(0, col) = random_char();
            rain.spaces[col] = below(rows) + 1;
        }
    }
    bool lower_stream = false;
    for (int row = 0; row <= rows;) {
        while (row <= rows && RAIN(row, col) == EMPTY) row++;
        if (row > rows) break;
        int top = row, length = 0;
        for (; row <= rows && RAIN(row, col) != EMPTY; row++, length++) {
            HEAD(row, col) = false;
            if (opt.changes && below(8) == 0) RAIN(row, col) = random_char();
        }
        if (row > rows) {
            RAIN(top, col) = EMPTY;
            break;
        }
        RAIN(row, col) = random_char();
        HEAD(row, col) = true;
        if (length > rain.length[col] || lower_stream) {
            RAIN(top, col) = EMPTY;
            RAIN(0, col) = EMPTY;
        }
        lower_stream = true;
        row++;
    }
}

static void step_rain(long frame, bool paused) {
    static const int rainbow_order[6] = {8, 16, 4, 12, 20, 0};
    for (int col = 0; col < cols; col += 2) {
        if (!paused && (!opt.async || frame % 4 + 1 > rain.speed[col])) {
            if (opt.old_scroll) scroll_old_style(col);
            else scroll_new_style(col);
        }
        for (int row = 0; row < rows; row++) {
            uint32_t c = opt.old_scroll ? RAIN(row, col) : RAIN(row + 1, col);
            bool head = !opt.old_scroll && HEAD(row + 1, col) && !opt.rainbow;
            int color = opt.rainbow ? RAINBOW + rainbow_order[below(6)] : rain.color[col] % opt.color_count;
            if (c == EMPTY) set(row, col, 0, 0, 0, false);
            else if (c == AMP) set(row, col, '&', LEVELS, 0, opt.bold > 0);
            else if (c == PIPE) set(row, col, '|', LEVELS - 1, color, opt.bold > 0);
            else set(row, col, opt.lambda && !head ? 0x3bb : c, head ? LEVELS : LEVELS - 1, color,
                     head ? opt.bold > 0 : opt.bold == 2 || (opt.bold == 1 && c % 2 == 0));
        }
    }
}

/* ---- the rain of the film ---------------------------------------------- */

enum { DROPS = 3 };
typedef struct { float row, speed; bool falling; } Drop;

static struct {
    float *glow, *fade;         /* per cell, per column */
    uint32_t *c;
    Drop *drops;
    int *color;
} film;

static void start_drop(int col, Drop *drop, float row) {
    drop->falling = true;
    drop->row = row;
    drop->speed = 0.2f + 0.5f * unit() * unit();
    film.fade[col] = 1 - drop->speed / (6 + 14 * unit());   /* a trail of 6 to 20 characters */
}

static void start_film(void) {
    free(film.glow); free(film.fade); free(film.c); free(film.drops); free(film.color);
    size_t cells = (size_t)rows * (size_t)cols;
    film.glow = allocate(cells, sizeof(float));
    film.c = allocate(cells, sizeof *film.c);
    film.fade = allocate((size_t)cols, sizeof(float));
    film.drops = allocate((size_t)cols * DROPS, sizeof(Drop));
    film.color = allocate((size_t)cols, sizeof(int));
    for (int col = 0; col < cols; col += 2) {
        film.color[col] = below(opt.color_count);
        if (below(5)) start_drop(col, &film.drops[col * DROPS], -unit() * (float)rows);
    }
}

/* A drop lights up the characters it passes, and they fade away. */
static void step_film(long frame, bool paused) {
    for (int col = 0; col < cols; col += 2) {
        int free_drop = -1, lowest = rows;
        if (!paused) for (int row = 0; row < rows; row++) {
            film.glow[row * cols + col] *= film.fade[col];
            if (film.glow[row * cols + col] > 0.1f && below(opt.changes ? 8 : 60) == 0) film.c[row * cols + col] = random_char();
        }
        for (int i = 0; i < DROPS; i++) {
            Drop *drop = &film.drops[col * DROPS + i];
            if (!drop->falling) { free_drop = i; continue; }
            if (paused) continue;
            int from = (int)drop->row;
            drop->row += drop->speed;
            for (int row = from < 0 ? 0 : from; row <= (int)drop->row && row < rows; row++) {
                if (drop->row < 0) break;
                if (row != from || from == 0) film.c[row * cols + col] = random_char();
                film.glow[row * cols + col] = row == (int)drop->row ? 2 : 1;
            }
            if (drop->row < (float)lowest) lowest = (int)drop->row;
            if (drop->row >= (float)rows) drop->falling = false;
        }
        if (!paused && free_drop >= 0 && lowest > rows / 3 && below(40) == 0) start_drop(col, &film.drops[col * DROPS + free_drop], -1);
        for (int row = 0; row < rows; row++) {
            float glow = film.glow[row * cols + col];
            uint32_t c = opt.lambda ? 0x3bb : film.c[row * cols + col];
            int color = opt.rainbow ? RAINBOW + (int)((col / 4 + row / 2 + frame / 6) % RAINBOW_COLORS) : film.color[col] % opt.color_count;
            int level = glow > 1.2f ? LEVELS : (int)(glow * (LEVELS - 1));
            set(row, col, level > 0 && c ? c : 0, level, color, level >= LEVELS ? opt.bold > 0 : opt.bold == 2);
        }
    }
}

/* ---- everything around it ---------------------------------------------- */

static void draw_message(void) {
    const char *line = opt.message;
    int lines = 1, width = 0, row, i;
    for (const char *p = line; *p; p++) if (*p == '\n') lines++;
    for (const char *p = line; p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) if (text_width(p) > width) width = text_width(p);
    row = (rows - lines) / 2;
    for (int r = row - 1; r <= row + lines; r++)
        for (int c = (cols - width) / 2 - 2; c < (cols - width) / 2 + width + 2; c++)
            if (r >= 0 && r < rows && c >= 0 && c < cols) set(r, c, 0, 0, 0, false);
    for (; lines > 0 && row < rows; lines--, row++) {
        int col = (cols - text_width(line)) / 2;
        while (*line && *line != '\n') {
            uint32_t c = next_char(&line);
            i = width_of(c);
            if (row >= 0 && col >= 0 && col + i <= cols && i > 0) set(row, col, c, LEVELS, 0, opt.bold > 0);
            col += i;
        }
        if (*line) line++;
    }
}

static void resize(void) {
    struct winsize size;
    if (ioctl(tty_out, TIOCGWINSZ, &size) == 0 && size.ws_col > 0 && size.ws_row > 0) {
        cols = size.ws_col;
        rows = size.ws_row;
    }
    free(screen);
    free(shown);
    screen = allocate((size_t)rows * (size_t)cols, sizeof(Cell));
    shown = allocate((size_t)rows * (size_t)cols, sizeof(Cell));
    start_rain();
    start_film();
    putf("\033[0m\033[2J");
}

static void set_named_color(int color) {
    opt.named = color;
    opt.color_count = 1;
    opt.colors[0] = NAMES[color].rgb;
    opt.rainbow = false;
}

/* "green", "#00ff41", or several with commas between them. */
static bool parse_colors(const char *text) {
    char part[16];
    opt.color_count = 0;
    opt.named = -1;
    while (opt.color_count < MAX_COLORS) {
        size_t n = strcspn(text, ",");
        unsigned value;
        int used = 0, i;
        if (n == 0 || n >= sizeof part) return false;
        memcpy(part, text, n);
        part[n] = 0;
        for (i = 0; i < 8 && strcasecmp(part, NAMES[i].name) != 0; i++) {}
        if (i < 8) {
            opt.named = opt.color_count == 0 && !text[n] ? i : -1;
            opt.colors[opt.color_count++] = NAMES[i].rgb;
        } else if (part[0] == '#' && n == 7 && sscanf(part + 1, "%6x%n", &value, &used) == 1 && used == 6) {
            opt.colors[opt.color_count++] = (Rgb){(uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value};
        } else {
            return false;
        }
        text += n;
        if (!*text++) return true;
    }
    return false;
}

static void usage(void) {
    puts("Usage: cmatrix [options]\n"
         "\n"
         "  -F, --film            fading trails and Japanese characters, as in the film\n"
         "  -c                    Japanese characters\n"
         "      --chars=TEXT      your own characters\n"
         "  -C COLOR              green, red, blue, white, yellow, cyan, magenta, black or\n"
         "                        #rrggbb. Several, as in -C red,#ff8800, are mixed\n"
         "  -r                    rainbow\n"
         "  -m                    lambda mode\n"
         "  -b, -B, -n            some, all or no characters bold (default: none)\n"
         "  -a                    asynchronous scroll\n"
         "  -o                    old-style scrolling\n"
         "  -k                    characters change while they fall\n"
         "  -u DELAY              0 (fast) to 10 (slow), default 4\n"
         "  -M MESSAGE            show a message in the center\n"
         "  -s                    screensaver: stop at the first key\n"
         "  -L                    lock: ignore keys. Stop it from another terminal\n"
         "  -t TTY                draw on this terminal\n"
         "      --colors=N        8, 256 or 24bit, if the terminal is not recognized\n"
         "      --frames=N        stop after N frames\n"
         "      --seed=N          the same rain every time\n"
         "  -V, -h                version, this help\n"
         "\n"
         "Keys: q quit, p pause, f film, c Japanese, a b B n r m as above, 0-9 speed,\n"
         "      ! @ # $ % ^ & red green yellow blue magenta cyan white");
}

/* Returns false to quit. */
static bool handle_key(int key, bool *paused) {
    static const char color_keys[] = "!@#$%^&";
    static const int color_of_key[] = {1, 2, 3, 4, 5, 6, 7};
    const char *found;
    if (opt.lock) return true;
    if (opt.screensaver || key == 'q') return false;
    if (key >= '0' && key <= '9') opt.delay = key - '0';
    else if (key && (found = strchr(color_keys, key))) set_named_color(color_of_key[found - color_keys]);
    else switch (key) {
        case 'a': opt.async = !opt.async; break;
        case 'b': opt.bold = 1; break;
        case 'B': opt.bold = 2; break;
        case 'n': opt.bold = 0; break;
        case 'L': opt.lock = true; break;
        case 'r': opt.rainbow = true; break;
        case 'm': opt.lambda = !opt.lambda; break;
        case 'c': if (opt.chars[0] == 0xff66) use_ascii(); else use_katakana(); break;
        case 'f': opt.film = !opt.film; memset(shown, 0xff, (size_t)rows * (size_t)cols * sizeof(Cell)); break;
        case 'p': case 'P': *paused = !*paused; break;
    }
    return true;
}

static void set_signals(void (*handler)(int)) {
    static const int numbers[] = {SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGTSTP, SIGWINCH};
    struct sigaction action = {.sa_handler = handler};
    for (size_t i = 0; i < sizeof numbers / sizeof *numbers; i++) sigaction(numbers[i], &action, NULL);
}

/* Gives the terminal back while the program is stopped with Ctrl-z. */
static void suspend(void) {
    leave_screen();
    set_signals(SIG_DFL);
    raise(SIGTSTP);
    set_signals(on_signal);
    enter_screen();
    resize();
}

int main(int argc, char *argv[]) {
    enum { CHARS = 256, COLORS, FRAMES, SEED };
    static const struct option longs[] = {
        {"film", no_argument, NULL, 'F'}, {"chars", required_argument, NULL, CHARS},
        {"colors", required_argument, NULL, COLORS}, {"frames", required_argument, NULL, FRAMES},
        {"seed", required_argument, NULL, SEED}, {"help", no_argument, NULL, 'h'},
        {"version", no_argument, NULL, 'V'}, {NULL, 0, NULL, 0},
    };
    struct timespec now;
    const char *tty = NULL;
    bool paused = false, own_chars = false, no_bold = false;
    int c;

    clock_gettime(CLOCK_REALTIME, &now);
    random_state = (uint64_t)now.tv_sec * 1000000007u ^ (uint64_t)now.tv_nsec << 20 ^ (uint64_t)getpid() ^ 1;
    color_mode = detect_color_mode();
    use_ascii();

    while ((c = getopt_long(argc, argv, "abBcfFhlLnrosmxkVM:u:C:t:", longs, NULL)) != -1) {
        switch (c) {
        case 'a': opt.async = true; break;
        case 'b': if (opt.bold != 2) opt.bold = 1; break;
        case 'B': opt.bold = 2; break;
        case 'n': no_bold = true; break;
        case 'c': use_katakana(); own_chars = true; break;
        case 'l': case 'x':     /* fonts for the Linux console and xterm */
            use_katakana(); own_chars = true; break;
        case 'f': color_mode = 8; break;
        case 'F':
            opt.film = true;
            if (!own_chars) use_katakana();
            break;
        case 'C':
            if (!parse_colors(optarg))
                die("invalid color: %s\nValid colors are green, red, blue, white, yellow, cyan, magenta, black and "
                    "#rrggbb,\nor several of them with commas in between.", optarg);
            break;
        case 'k': opt.changes = true; break;
        case 'L': opt.lock = true; break;
        case 'm': opt.lambda = true; break;
        case 'M': opt.message = optarg; break;
        case 'o': opt.old_scroll = true; break;
        case 'r': opt.rainbow = true; break;
        case 's': opt.screensaver = true; break;
        case 't': tty = optarg; break;
        case 'u': opt.delay = atoi(optarg); break;
        case CHARS:
            if (!use_custom(optarg)) die("--chars needs at least one visible character");
            own_chars = true;
            break;
        case COLORS:
            if (strcmp(optarg, "8") == 0) color_mode = 8;
            else if (strcmp(optarg, "256") == 0) color_mode = 256;
            else if (strcmp(optarg, "24bit") == 0 || strcmp(optarg, "truecolor") == 0) color_mode = 24;
            else die("--colors is 8, 256 or 24bit");
            break;
        case FRAMES: opt.frames = atol(optarg); break;
        case SEED: random_state = strtoull(optarg, NULL, 10) * 2654435761u + 1; break;
        case 'h': usage(); return 0;
        case 'V': puts("CMatrix version " VERSION " (cmatrix-next)"); return 0;
        default: usage(); return EXIT_FAILURE;
        }
    }
    if (no_bold) opt.bold = 0;
    if (opt.delay < 0) opt.delay = 0;
    if (opt.lock && !opt.message) opt.message = "Computer locked.";
    if (opt.message && !*opt.message) opt.message = NULL;
    if (opt.named >= 0) opt.colors[0] = NAMES[opt.named].rgb;

    if (tty && (tty_in = tty_out = open(tty, O_RDWR)) < 0) die("cannot open %s: %s", tty, strerror(errno));
    if (!tty && !isatty(STDOUT_FILENO)) die("the output is not a terminal");
    if (!tty && !isatty(STDIN_FILENO)) {
        int fd = open("/dev/tty", O_RDONLY);
        if (fd >= 0) tty_in = fd;
    }

    set_signals(on_signal);
    enter_screen();
    resize();
    for (long frame = 1;; frame++) {
        struct pollfd input = {tty_in, POLLIN, 0};
        unsigned char keys[64];
        bool quit = false;

        if (opt.film) step_film(frame, paused);
        else step_rain(frame, paused);
        if (opt.message) draw_message();
        if (!draw() || (opt.frames && frame >= opt.frames)) break;

        if (poll(&input, 1, opt.delay ? opt.delay * 10 : 1) > 0) {
            ssize_t n = read(tty_in, keys, sizeof keys);
            /* a terminal that is closed can always be read, and has nothing */
            if (n <= 0 && (input.revents & (POLLHUP | POLLERR | POLLNVAL))) break;
            if (n == 0) poll(NULL, 0, opt.delay * 10);
            for (ssize_t i = 0; i < n && !quit; i++) quit = !handle_key(keys[i], &paused);
        }
        int number = caught;
        caught = 0;
        if (number == SIGWINCH) resize();
        else if (number == SIGTERM || number == SIGHUP) quit = true;
        else if (number && !opt.lock) {
            if (number == SIGTSTP) suspend();
            else quit = true;
        }
        if (quit) break;
    }
    leave_screen();
    return 0;
}
