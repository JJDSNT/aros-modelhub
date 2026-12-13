#include "textio.h"

/* Catalog index, version 1: one generation of the mutable catalog records.
 *
 *   passarela-index 1
 *   generation <n>
 *   package <id> <source> <days> <minute> <tick>
 *   alias <id> <name>
 *   location <artifact> <size> <days> <minute> <tick> <integrity> <days> <minute> <tick> <path>
 *   checksum <SHA-256 of every preceding byte>
 *
 * Records of each kind are sorted and unique, so validation and lookup stay
 * linear and logarithmic. Unknown record kinds are ignored; a different
 * version number is rejected. */

static const char header[] = "passarela-index";
static const char *const integrity_names[] = {"unverified", "verified", "mismatch"};

void pas_index_init(struct pas_index *index)
{
    index->generation = 0;
    index->package_count = index->alias_count = index->location_count = 0;
    index->packages = 0;
    index->aliases = 0;
    index->locations = 0;
    index->block = 0;
}

void pas_index_free(struct pas_index *index, const struct pas_alloc *allocator)
{
    if (index->block)
        allocator->free(index->block, allocator->context);
    pas_index_init(index);
}

static int reserve(struct pas_index *index, unsigned packages, unsigned aliases, unsigned locations,
                   const struct pas_alloc *allocator)
{
    const size_t bytes = (size_t)locations * sizeof(struct pas_location_rec) +
                         (size_t)packages * sizeof(struct pas_package_rec) +
                         (size_t)aliases * sizeof(struct pas_alias_rec) + 8;
    char *block = allocator->alloc(bytes, allocator->context);
    if (!block)
        return PAS_NO_MEMORY;
    index->block = block;
    index->locations = (struct pas_location_rec *)block;
    block += (size_t)locations * sizeof(struct pas_location_rec);
    index->packages = (struct pas_package_rec *)block;
    block += (size_t)packages * sizeof(struct pas_package_rec);
    index->aliases = (struct pas_alias_rec *)block;
    return PAS_OK;
}

static int valid_integrity(int value)
{
    return value >= PAS_INTEGRITY_UNVERIFIED && value <= PAS_INTEGRITY_MISMATCH;
}

static int valid_location(const struct pas_location_rec *l)
{
    return valid_integrity(l->integrity) && pas_valid_path(l->path);
}

/* Checks order and uniqueness: each array strictly increasing. */
static int ordered(const struct pas_index *index)
{
    for (unsigned i = 0; i < index->package_count; ++i)
        if (!pas_valid_token(index->packages[i].source) ||
            (i && pas_digest_compare(index->packages[i - 1].id, index->packages[i].id) >= 0))
            return 0;
    for (unsigned i = 0; i < index->alias_count; ++i)
        if (!pas_valid_alias(index->aliases[i].name) ||
            pas_index_find_package(index, index->aliases[i].package) < 0 ||
            (i && pas_alias_compare(index->aliases[i - 1].name, index->aliases[i].name) >= 0))
            return 0;
    for (unsigned i = 0; i < index->location_count; ++i)
        if (!valid_location(&index->locations[i]) ||
            (i && pas_digest_compare(index->locations[i - 1].artifact,
                                    index->locations[i].artifact) >= 0))
            return 0;
    return 1;
}

static void w_date(struct pas_writer *w, const struct pas_date *d)
{
    w_text(w, " ");
    w_u64(w, d->days);
    w_text(w, " ");
    w_u64(w, d->minute);
    w_text(w, " ");
    w_u64(w, d->tick);
}

size_t pas_index_write(const struct pas_index *index, char *buffer, size_t capacity)
{
    if (!index || !index->generation || !ordered(index))
        return 0;
    struct pas_writer w = {buffer, capacity, 0};
    w_text(&w, header);
    w_text(&w, " 1\ngeneration ");
    w_u64(&w, index->generation);
    w_text(&w, "\n");
    for (unsigned i = 0; i < index->package_count; ++i) {
        const struct pas_package_rec *p = &index->packages[i];
        w_text(&w, "package ");
        w_digest(&w, p->id);
        w_text(&w, " ");
        w_text(&w, p->source);
        w_date(&w, &p->registered);
        w_text(&w, "\n");
    }
    for (unsigned i = 0; i < index->alias_count; ++i) {
        w_text(&w, "alias ");
        w_digest(&w, index->aliases[i].package);
        w_text(&w, " ");
        w_text(&w, index->aliases[i].name);
        w_text(&w, "\n");
    }
    for (unsigned i = 0; i < index->location_count; ++i) {
        const struct pas_location_rec *l = &index->locations[i];
        w_text(&w, "location ");
        w_digest(&w, l->artifact);
        w_text(&w, " ");
        w_u64(&w, l->size);
        w_date(&w, &l->date);
        w_text(&w, " ");
        w_text(&w, integrity_names[l->integrity]);
        w_date(&w, &l->verified);
        w_text(&w, " ");
        w_text(&w, l->path);
        w_text(&w, "\n");
    }
    const size_t body = w.length;
    w_text(&w, "checksum ");
    const size_t total = w.length + PAS_DIGEST_HEX + 1;
    if (buffer && total <= capacity) {
        uint8_t digest[PAS_DIGEST_BYTES];
        if (pas_sha256(buffer, body, digest) != 0)
            return 0;
        w_digest(&w, digest);
        w_text(&w, "\n");
    }
    return total;
}

static int starts_with(const char *line, size_t length, const char *prefix)
{
    size_t n = 0;
    for (; prefix[n]; ++n)
        if (n >= length || line[n] != prefix[n])
            return 0;
    return 1;
}

static int parse_date(char **rest, struct pas_date *d)
{
    return parse_u32(next_field(rest), &d->days) && parse_u32(next_field(rest), &d->minute) &&
           parse_u32(next_field(rest), &d->tick);
}

static int parse_digest(char *text, uint8_t *digest)
{
    return text && pas_hex_decode(text, pas_strnlen(text, PAS_DIGEST_HEX + 1), digest);
}

int pas_index_parse(char *buffer, size_t length, const struct pas_alloc *allocator,
                   struct pas_index *index)
{
    if (!buffer || !allocator || !index)
        return PAS_INVALID;
    pas_index_init(index);
    if (length > PAS_INDEX_MAX_BYTES)
        return PAS_LIMIT;
    if (!length || buffer[length - 1] != '\n')
        return PAS_MALFORMED;

    /* Checksum: the last line covers every byte before it. */
    size_t last = length - 1;
    while (last && buffer[last - 1] != '\n')
        --last;
    const size_t checksum_text = sizeof("checksum ") - 1;
    if (length - last != checksum_text + PAS_DIGEST_HEX + 1 ||
        !starts_with(buffer + last, length - last, "checksum "))
        return PAS_MALFORMED;
    uint8_t stored[PAS_DIGEST_BYTES], actual[PAS_DIGEST_BYTES];
    if (!pas_hex_decode(buffer + last + checksum_text, PAS_DIGEST_HEX, stored) ||
        pas_sha256(buffer, last, actual) != 0 || pas_digest_compare(stored, actual))
        return PAS_MALFORMED;

    /* First pass: count records without modifying the buffer. */
    unsigned packages = 0, aliases = 0, locations = 0;
    for (size_t p = 0; p < last;) {
        size_t end = p;
        while (end < last && buffer[end] != '\n')
            ++end;
        packages += starts_with(buffer + p, end - p, "package ");
        aliases += starts_with(buffer + p, end - p, "alias ");
        locations += starts_with(buffer + p, end - p, "location ");
        p = end + 1;
    }
    int status = reserve(index, packages, aliases, locations, allocator);
    if (status != PAS_OK)
        return status;

    size_t position = 0;
    char *line;
    status = PAS_MALFORMED;
    if (next_line(buffer, last, &position, &line) != 1)
        goto fail;
    char *value = split_key(line);
    if (!streq(line, header))
        goto fail;
    uint64_t version;
    if (!parse_u64(value, &version) || !version)
        goto fail;
    if (version != 1) {
        status = PAS_UNSUPPORTED;
        goto fail;
    }
    if (next_line(buffer, last, &position, &line) != 1)
        goto fail;
    value = split_key(line);
    if (!streq(line, "generation") || !parse_u64(value, &index->generation) || !index->generation)
        goto fail;

    int read;
    while ((read = next_line(buffer, last, &position, &line)) == 1) {
        char *rest = split_key(line);
        if (streq(line, "package")) {
            struct pas_package_rec *p = &index->packages[index->package_count++];
            if (!parse_digest(next_field(&rest), p->id) || !(p->source = next_field(&rest)) ||
                !parse_date(&rest, &p->registered) || *rest)
                goto fail;
        } else if (streq(line, "alias")) {
            struct pas_alias_rec *a = &index->aliases[index->alias_count++];
            if (!parse_digest(next_field(&rest), a->package) || !*rest)
                goto fail;
            a->name = rest;
        } else if (streq(line, "location")) {
            struct pas_location_rec *l = &index->locations[index->location_count++];
            char *integrity;
            if (!parse_digest(next_field(&rest), l->artifact) ||
                !parse_u64(next_field(&rest), &l->size) || !parse_date(&rest, &l->date) ||
                !(integrity = next_field(&rest)))
                goto fail;
            l->integrity = -1;
            for (int i = 0; i < 3; ++i)
                if (streq(integrity, integrity_names[i]))
                    l->integrity = i;
            if (!parse_date(&rest, &l->verified) || !*rest)
                goto fail;
            l->path = rest;
        } else if (streq(line, "generation")) {
            goto fail;
        }
        /* other kinds: ignored */
    }
    if (read < 0 || !ordered(index))
        goto fail;
    return PAS_OK;
fail:
    pas_index_free(index, allocator);
    return status;
}

int pas_index_find_package(const struct pas_index *index, const uint8_t *id)
{
    unsigned low = 0, high = index->package_count;
    while (low < high) {
        const unsigned middle = low + (high - low) / 2;
        const int c = pas_digest_compare(index->packages[middle].id, id);
        if (!c)
            return (int)middle;
        if (c < 0)
            low = middle + 1;
        else
            high = middle;
    }
    return -1;
}

int pas_index_find_alias(const struct pas_index *index, const char *name)
{
    unsigned low = 0, high = index->alias_count;
    while (low < high) {
        const unsigned middle = low + (high - low) / 2;
        const int c = pas_alias_compare(index->aliases[middle].name, name);
        if (!c)
            return (int)middle;
        if (c < 0)
            low = middle + 1;
        else
            high = middle;
    }
    return -1;
}

int pas_index_find_location(const struct pas_index *index, const uint8_t *artifact)
{
    unsigned low = 0, high = index->location_count;
    while (low < high) {
        const unsigned middle = low + (high - low) / 2;
        const int c = pas_digest_compare(index->locations[middle].artifact, artifact);
        if (!c)
            return (int)middle;
        if (c < 0)
            low = middle + 1;
        else
            high = middle;
    }
    return -1;
}

/* Inserts item at position of a sorted array of count elements. */
static void insert_at(void *array, unsigned count, unsigned position, const void *item, size_t size)
{
    char *base = array;
    for (unsigned i = count; i > position; --i)
        pas_copy(base + (size_t)i * size, base + (size_t)(i - 1) * size, size);
    pas_copy(base + (size_t)position * size, item, size);
}

static unsigned package_position(const struct pas_index *x, const uint8_t *id)
{
    unsigned i = 0;
    while (i < x->package_count && pas_digest_compare(x->packages[i].id, id) < 0)
        ++i;
    return i;
}

int pas_index_apply(const struct pas_index *base, const struct pas_change *change,
                   const struct pas_alloc *allocator, struct pas_index *result)
{
    if (!base || !change || !allocator || !result)
        return PAS_INVALID;
    pas_index_init(result);
    if (base->generation == UINT64_MAX)
        return PAS_LIMIT;
    if ((change->alias && (!pas_valid_alias(change->alias) || !change->alias_package)) ||
        (change->package && !pas_valid_token(change->package->source)) ||
        (change->location_count && !change->locations))
        return PAS_INVALID;
    for (unsigned i = 0; i < change->location_count; ++i)
        if (!valid_location(&change->locations[i]))
            return PAS_INVALID;
    if ((uint64_t)base->location_count + change->location_count > 0x7fffffffu ||
        base->package_count >= 0x7fffffffu || base->alias_count >= 0x7fffffffu)
        return PAS_LIMIT;

    int status = reserve(result, base->package_count + 1, base->alias_count + 1,
                         base->location_count + change->location_count, allocator);
    if (status != PAS_OK)
        return status;
    result->generation = base->generation + 1;
    result->package_count = base->package_count;
    result->alias_count = base->alias_count;
    result->location_count = base->location_count;
    pas_copy(result->packages, base->packages, base->package_count * sizeof(*base->packages));
    pas_copy(result->aliases, base->aliases, base->alias_count * sizeof(*base->aliases));
    pas_copy(result->locations, base->locations, base->location_count * sizeof(*base->locations));

    if (change->package && pas_index_find_package(result, change->package->id) < 0) {
        insert_at(result->packages, result->package_count,
                  package_position(result, change->package->id), change->package,
                  sizeof(*change->package));
        ++result->package_count;
    }
    if (change->alias) {
        if (pas_index_find_package(result, change->alias_package) < 0) {
            status = PAS_NOT_FOUND;
            goto fail;
        }
        const int found = pas_index_find_alias(result, change->alias);
        if (found >= 0) {
            struct pas_alias_rec *a = &result->aliases[found];
            if (pas_digest_compare(a->package, change->alias_package) &&
                !(change->flags & PAS_CHANGE_REPLACE_ALIAS)) {
                status = PAS_EXISTS;
                goto fail;
            }
            a->name = change->alias;
            pas_copy(a->package, change->alias_package, PAS_DIGEST_BYTES);
        } else {
            struct pas_alias_rec a;
            a.name = change->alias;
            pas_copy(a.package, change->alias_package, PAS_DIGEST_BYTES);
            unsigned i = 0;
            while (i < result->alias_count && pas_alias_compare(result->aliases[i].name, a.name) < 0)
                ++i;
            insert_at(result->aliases, result->alias_count, i, &a, sizeof(a));
            ++result->alias_count;
        }
    }
    for (unsigned k = 0; k < change->location_count; ++k) {
        const struct pas_location_rec *l = &change->locations[k];
        const int found = pas_index_find_location(result, l->artifact);
        if (found >= 0) {
            result->locations[found] = *l;
            continue;
        }
        unsigned i = 0;
        while (i < result->location_count &&
               pas_digest_compare(result->locations[i].artifact, l->artifact) < 0)
            ++i;
        insert_at(result->locations, result->location_count, i, l, sizeof(*l));
        ++result->location_count;
    }
    return PAS_OK;
fail:
    pas_index_free(result, allocator);
    return status;
}
