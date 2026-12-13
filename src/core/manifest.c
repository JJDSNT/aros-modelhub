#include "textio.h"

/* Canonical manifest, version 1:
 *
 *   passarela-manifest 1
 *   modality <value>             optional, absent when unknown
 *   license <value>              optional
 *   provenance <value>           optional
 *   file                         one block per file, in package order
 *   name <name>
 *   role <token>
 *   format <token> <declared|inferred>   optional, absent when unknown
 *   size <decimal>
 *   sha256 <64 lowercase hex>
 *   end
 *
 * The SHA-256 of these bytes is the package id. A reader ignores unknown
 * keys, so later versions can add fields; a different version number is
 * rejected. */

static const char header[] = "passarela-manifest";

int pas_manifest_validate(const struct pas_manifest *m)
{
    if (!m || !m->files || !m->file_count || m->file_count > PAS_MANIFEST_MAX_FILES)
        return PAS_INVALID;
    if ((m->modality && !pas_valid_value(m->modality)) ||
        (m->license && !pas_valid_value(m->license)) ||
        (m->provenance && !pas_valid_value(m->provenance)))
        return PAS_INVALID;
    for (unsigned i = 0; i < m->file_count; ++i) {
        const struct pas_file *f = &m->files[i];
        if (!pas_valid_name(f->name) || !pas_valid_token(f->role))
            return PAS_INVALID;
        if (f->format ? !pas_valid_token(f->format) ||
                            (f->format_evidence != PAS_EVIDENCE_DECLARED &&
                             f->format_evidence != PAS_EVIDENCE_INFERRED)
                      : f->format_evidence != PAS_EVIDENCE_UNKNOWN)
            return PAS_INVALID;
        for (unsigned j = 0; j < i; ++j)
            if (!pas_alias_compare(m->files[j].name, f->name))
                return PAS_INVALID;
    }
    return PAS_OK;
}

size_t pas_manifest_write(const struct pas_manifest *m, char *buffer, size_t capacity)
{
    if (pas_manifest_validate(m) != PAS_OK)
        return 0;
    struct pas_writer w = {buffer, capacity, 0};
    w_text(&w, header);
    w_text(&w, " 1\n");
    const char *keys[] = {"modality ", "license ", "provenance "};
    const char *values[] = {m->modality, m->license, m->provenance};
    for (unsigned k = 0; k < 3; ++k)
        if (values[k]) {
            w_text(&w, keys[k]);
            w_text(&w, values[k]);
            w_text(&w, "\n");
        }
    for (unsigned i = 0; i < m->file_count; ++i) {
        const struct pas_file *f = &m->files[i];
        w_text(&w, "file\nname ");
        w_text(&w, f->name);
        w_text(&w, "\nrole ");
        w_text(&w, f->role);
        if (f->format) {
            w_text(&w, "\nformat ");
            w_text(&w, f->format);
            w_text(&w, f->format_evidence == PAS_EVIDENCE_DECLARED ? " declared" : " inferred");
        }
        w_text(&w, "\nsize ");
        w_u64(&w, f->size);
        w_text(&w, "\nsha256 ");
        w_digest(&w, f->sha256);
        w_text(&w, "\nend\n");
    }
    return w.length;
}

static int version_status(char *value)
{
    uint64_t version;
    if (!parse_u64(value, &version) || version == 0)
        return PAS_MALFORMED;
    return version == 1 ? PAS_OK : PAS_UNSUPPORTED;
}

int pas_manifest_parse(char *buffer, size_t length, struct pas_manifest *m, struct pas_file *files)
{
    if (!buffer || !m || !files)
        return PAS_INVALID;
    if (length > PAS_MANIFEST_MAX_BYTES)
        return PAS_LIMIT;
    m->modality = m->license = m->provenance = 0;
    m->file_count = 0;
    m->files = files;
    size_t position = 0;
    char *line;
    if (next_line(buffer, length, &position, &line) != 1)
        return PAS_MALFORMED;
    char *value = split_key(line);
    if (!streq(line, header))
        return PAS_MALFORMED;
    const int version = version_status(value);
    if (version != PAS_OK)
        return version;

    struct pas_file *f = 0;
    unsigned seen = 0; /* keys seen in the current block */
    int status;
    while ((status = next_line(buffer, length, &position, &line)) == 1) {
        value = split_key(line);
        if (!f) {
            const char **slot = streq(line, "modality") ? &m->modality
                              : streq(line, "license") ? &m->license
                              : streq(line, "provenance") ? &m->provenance : 0;
            if (slot) {
                if (m->file_count || *slot || !pas_valid_value(value))
                    return PAS_MALFORMED;
                *slot = value;
                continue;
            }
            if (streq(line, "file") && !*value) {
                if (m->file_count == PAS_MANIFEST_MAX_FILES)
                    return PAS_LIMIT;
                f = &files[m->file_count];
                f->name = f->role = f->format = 0;
                f->format_evidence = PAS_EVIDENCE_UNKNOWN;
                seen = 0;
                continue;
            }
            if (m->file_count) /* only file blocks follow the first one */
                return PAS_MALFORMED;
            continue; /* unknown package key */
        }
        unsigned bit = 0;
        if (streq(line, "name")) {
            bit = 1;
            if (!pas_valid_name(value))
                return PAS_MALFORMED;
            f->name = value;
        } else if (streq(line, "role")) {
            bit = 2;
            if (!pas_valid_token(value))
                return PAS_MALFORMED;
            f->role = value;
        } else if (streq(line, "format")) {
            bit = 4;
            char *rest = value, *token = next_field(&rest), *evidence = next_field(&rest);
            if (!token || !evidence || *rest || !pas_valid_token(token))
                return PAS_MALFORMED;
            if (streq(evidence, "declared"))
                f->format_evidence = PAS_EVIDENCE_DECLARED;
            else if (streq(evidence, "inferred"))
                f->format_evidence = PAS_EVIDENCE_INFERRED;
            else
                return PAS_MALFORMED;
            f->format = token;
        } else if (streq(line, "size")) {
            bit = 8;
            if (!parse_u64(value, &f->size))
                return PAS_MALFORMED;
        } else if (streq(line, "sha256")) {
            bit = 16;
            if (!pas_hex_decode(value, pas_strnlen(value, PAS_DIGEST_HEX + 1), f->sha256))
                return PAS_MALFORMED;
        } else if (streq(line, "end") && !*value) {
            if ((seen & (1 | 2 | 8 | 16)) != (1 | 2 | 8 | 16))
                return PAS_MALFORMED;
            for (unsigned j = 0; j < m->file_count; ++j)
                if (!pas_alias_compare(files[j].name, f->name))
                    return PAS_MALFORMED;
            ++m->file_count;
            f = 0;
            continue;
        } else {
            continue; /* unknown file key */
        }
        if (seen & bit)
            return PAS_MALFORMED;
        seen |= bit;
    }
    if (status < 0 || f || !m->file_count)
        return PAS_MALFORMED;
    return PAS_OK;
}
