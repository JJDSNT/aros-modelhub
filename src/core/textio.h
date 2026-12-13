#ifndef PASSARELA_TEXTIO_H
#define PASSARELA_TEXTIO_H

/* Internal: bounded writer and line reader shared by the formats. */
#include "core.h"

struct pas_writer {
    char *buffer;
    size_t capacity, length;
};

static inline void w_bytes(struct pas_writer *w, const char *text, size_t bytes)
{
    for (size_t i = 0; i < bytes; ++i, ++w->length)
        if (w->buffer && w->length < w->capacity)
            w->buffer[w->length] = text[i];
}

static inline void w_text(struct pas_writer *w, const char *text)
{
    w_bytes(w, text, pas_strnlen(text, (size_t)-1));
}

static inline void w_u64(struct pas_writer *w, uint64_t value)
{
    char digits[20];
    unsigned n = 0;
    do {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    while (n)
        w_bytes(w, &digits[--n], 1);
}

static inline void w_digest(struct pas_writer *w, const uint8_t *digest)
{
    char text[PAS_DIGEST_HEX + 1];
    pas_hex_encode(digest, text);
    w_bytes(w, text, PAS_DIGEST_HEX);
}

/* Decimal without sign or superfluous leading zeros, checked for overflow. */
static inline int parse_u64(const char *text, uint64_t *value)
{
    uint64_t v = 0;
    size_t n = 0;
    if (!text || !*text || (text[0] == '0' && text[1]))
        return 0;
    for (; text[n]; ++n) {
        const unsigned d = (unsigned)(text[n] - '0');
        if (d > 9 || v > (UINT64_MAX - d) / 10)
            return 0;
        v = v * 10 + d;
    }
    *value = v;
    return 1;
}

static inline int parse_u32(const char *text, uint32_t *value)
{
    uint64_t v;
    if (!parse_u64(text, &v) || v > 0xffffffffu)
        return 0;
    *value = (uint32_t)v;
    return 1;
}

/* Splits the next line in place: replaces its newline with NUL. Every line
 * must end with a newline; NUL and CR are rejected. */
static inline int next_line(char *buffer, size_t length, size_t *position, char **line)
{
    size_t p = *position;
    if (p >= length)
        return 0;
    *line = buffer + p;
    for (; p < length; ++p) {
        if (buffer[p] == '\n') {
            buffer[p] = 0;
            *position = p + 1;
            return 1;
        }
        if (!buffer[p] || buffer[p] == '\r')
            return -1;
    }
    return -1;
}

/* "key value": splits at the first space; value is "" without one. */
static inline char *split_key(char *line)
{
    for (char *p = line; *p; ++p)
        if (*p == ' ') {
            *p = 0;
            return p + 1;
        }
    return line + pas_strnlen(line, (size_t)-1);
}

/* Splits the next space-separated field off *rest. */
static inline char *next_field(char **rest)
{
    char *start = *rest, *p = start;
    if (!*start)
        return 0;
    while (*p && *p != ' ')
        ++p;
    if (*p)
        *p++ = 0;
    *rest = p;
    return start;
}

static inline int streq(const char *a, const char *b)
{
    while (*a && *a == *b)
        ++a, ++b;
    return *a == *b;
}

#endif
