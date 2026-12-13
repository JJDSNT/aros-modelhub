#include "core.h"

size_t pas_strnlen(const char *text, size_t limit)
{
    size_t n = 0;
    while (n < limit && text[n])
        ++n;
    return n;
}

void pas_copy(void *to, const void *from, size_t bytes)
{
    unsigned char *d = to;
    const unsigned char *s = from;
    while (bytes--)
        *d++ = *s++;
}

int pas_digest_compare(const uint8_t *a, const uint8_t *b)
{
    for (unsigned i = 0; i < PAS_DIGEST_BYTES; ++i)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

static unsigned char fold(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + 32) : c;
}

int pas_alias_compare(const char *a, const char *b)
{
    for (;; ++a, ++b) {
        const unsigned char x = fold((unsigned char)*a), y = fold((unsigned char)*b);
        if (x != y)
            return x < y ? -1 : 1;
        if (!x)
            return 0;
    }
}

void pas_hex_encode(const uint8_t digest[PAS_DIGEST_BYTES], char text[PAS_DIGEST_HEX + 1])
{
    static const char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < PAS_DIGEST_BYTES; ++i) {
        text[2 * i] = hex[digest[i] >> 4];
        text[2 * i + 1] = hex[digest[i] & 15];
    }
    text[PAS_DIGEST_HEX] = 0;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

int pas_hex_decode(const char *text, size_t length, uint8_t digest[PAS_DIGEST_BYTES])
{
    if (length != PAS_DIGEST_HEX)
        return 0;
    for (unsigned i = 0; i < PAS_DIGEST_BYTES; ++i) {
        const int high = hex_value(text[2 * i]), low = hex_value(text[2 * i + 1]);
        if (high < 0 || low < 0)
            return 0;
        digest[i] = (uint8_t)(high << 4 | low);
    }
    return 1;
}

int pas_is_digest_text(const char *text)
{
    uint8_t digest[PAS_DIGEST_BYTES];
    return text && pas_strnlen(text, PAS_DIGEST_HEX + 1) == PAS_DIGEST_HEX &&
           pas_hex_decode(text, PAS_DIGEST_HEX, digest);
}

/* Printable UTF-8: no control characters, no DEL, well-formed shortest
 * sequences without surrogates. */
static int printable_utf8(const char *text, size_t length)
{
    const unsigned char *p = (const unsigned char *)text, *end = p + length;
    while (p < end) {
        unsigned c = *p++, extra, value, minimum;
        if (c < 0x80) {
            if (c < 0x20 || c == 0x7f)
                return 0;
            continue;
        }
        if ((c & 0xe0) == 0xc0)
            extra = 1, value = c & 0x1f, minimum = 0x80;
        else if ((c & 0xf0) == 0xe0)
            extra = 2, value = c & 0x0f, minimum = 0x800;
        else if ((c & 0xf8) == 0xf0)
            extra = 3, value = c & 0x07, minimum = 0x10000;
        else
            return 0;
        if ((size_t)(end - p) < extra)
            return 0;
        while (extra--) {
            if ((*p & 0xc0) != 0x80)
                return 0;
            value = value << 6 | (*p++ & 0x3f);
        }
        if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            return 0;
        if (value >= 0x80 && value < 0xa0) /* C1 controls */
            return 0;
    }
    return 1;
}

static int bounded_printable(const char *text, size_t maximum)
{
    if (!text)
        return 0;
    const size_t length = pas_strnlen(text, maximum + 1);
    return length && length <= maximum && printable_utf8(text, length);
}

int pas_valid_value(const char *text)
{
    if (!bounded_printable(text, PAS_VALUE_MAX))
        return 0;
    const size_t length = pas_strnlen(text, PAS_VALUE_MAX);
    return text[0] != ' ' && text[length - 1] != ' ';
}

int pas_valid_path(const char *text)
{
    return bounded_printable(text, PAS_PATH_MAX);
}

int pas_valid_token(const char *text)
{
    if (!text)
        return 0;
    size_t n = 0;
    for (; text[n]; ++n) {
        const char c = text[n];
        if (n >= PAS_TOKEN_MAX ||
            !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
              c == '+' || c == '-'))
            return 0;
    }
    return n > 0;
}

/* A name inside a package: one path component, portable to the AROS and
 * host file systems used for future managed storage. */
int pas_valid_name(const char *text)
{
    if (!bounded_printable(text, PAS_NAME_MAX))
        return 0;
    const size_t length = pas_strnlen(text, PAS_NAME_MAX);
    if (text[0] == ' ' || text[length - 1] == ' ' || text[length - 1] == '.')
        return 0;
    if ((length == 1 && text[0] == '.') || (length == 2 && text[0] == '.' && text[1] == '.'))
        return 0;
    for (size_t i = 0; i < length; ++i) {
        const char c = text[i];
        if (c == '/' || c == ':' || c == '\\' || c == '"' || c == '*' || c == '?' ||
            c == '#' || c == '<' || c == '>' || c == '|')
            return 0;
    }
    return 1;
}

int pas_valid_alias(const char *text)
{
    if (!text)
        return 0;
    size_t n = 0;
    for (; text[n]; ++n) {
        const char c = text[n];
        const int alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (n >= PAS_ALIAS_MAX || !(alnum || (n && (c == '.' || c == '_' || c == '+' || c == '-'))))
            return 0;
    }
    /* A package id in text form selects the package itself. */
    return n > 0 && !pas_is_digest_text(text);
}

const char *pas_infer_format(const uint8_t *head, size_t bytes)
{
    if (bytes >= 4 && head[0] == 'G' && head[1] == 'G' && head[2] == 'U' && head[3] == 'F')
        return "gguf";
    /* ORT format: FlatBuffers file identifier "ORTM" after the root offset. */
    if (bytes >= 8 && head[4] == 'O' && head[5] == 'R' && head[6] == 'T' && head[7] == 'M')
        return "ort";
    return 0;
}
