#include "textio.h"

/* Canonical manifest, version 1:
 *
 *   modelhub-manifest 1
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

static const char header[] = "modelhub-manifest";

int mh_manifest_validate(const struct mh_manifest *m)
{
    if (!m || !m->files || !m->file_count || m->file_count > MH_MANIFEST_MAX_FILES)
        return MH_INVALID;
    if ((m->modality && !mh_valid_value(m->modality)) ||
        (m->license && !mh_valid_value(m->license)) ||
        (m->provenance && !mh_valid_value(m->provenance)))
        return MH_INVALID;
    for (unsigned i = 0; i < m->file_count; ++i) {
        const struct mh_file *f = &m->files[i];
        if (!mh_valid_name(f->name) || !mh_valid_token(f->role))
            return MH_INVALID;
        if (f->format ? !mh_valid_token(f->format) ||
                            (f->format_evidence != MH_EVIDENCE_DECLARED &&
                             f->format_evidence != MH_EVIDENCE_INFERRED)
                      : f->format_evidence != MH_EVIDENCE_UNKNOWN)
            return MH_INVALID;
        for (unsigned j = 0; j < i; ++j)
            if (!mh_alias_compare(m->files[j].name, f->name))
                return MH_INVALID;
    }
    return MH_OK;
}

size_t mh_manifest_write(const struct mh_manifest *m, char *buffer, size_t capacity)
{
    if (mh_manifest_validate(m) != MH_OK)
        return 0;
    struct mh_writer w = {buffer, capacity, 0};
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
        const struct mh_file *f = &m->files[i];
        w_text(&w, "file\nname ");
        w_text(&w, f->name);
        w_text(&w, "\nrole ");
        w_text(&w, f->role);
        if (f->format) {
            w_text(&w, "\nformat ");
            w_text(&w, f->format);
            w_text(&w, f->format_evidence == MH_EVIDENCE_DECLARED ? " declared" : " inferred");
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
        return MH_MALFORMED;
    return version == 1 ? MH_OK : MH_UNSUPPORTED;
}

int mh_manifest_parse(char *buffer, size_t length, struct mh_manifest *m, struct mh_file *files)
{
    if (!buffer || !m || !files)
        return MH_INVALID;
    if (length > MH_MANIFEST_MAX_BYTES)
        return MH_LIMIT;
    m->modality = m->license = m->provenance = 0;
    m->file_count = 0;
    m->files = files;
    size_t position = 0;
    char *line;
    if (next_line(buffer, length, &position, &line) != 1)
        return MH_MALFORMED;
    char *value = split_key(line);
    if (!streq(line, header))
        return MH_MALFORMED;
    const int version = version_status(value);
    if (version != MH_OK)
        return version;

    struct mh_file *f = 0;
    unsigned seen = 0; /* keys seen in the current block */
    int status;
    while ((status = next_line(buffer, length, &position, &line)) == 1) {
        value = split_key(line);
        if (!f) {
            const char **slot = streq(line, "modality") ? &m->modality
                              : streq(line, "license") ? &m->license
                              : streq(line, "provenance") ? &m->provenance : 0;
            if (slot) {
                if (m->file_count || *slot || !mh_valid_value(value))
                    return MH_MALFORMED;
                *slot = value;
                continue;
            }
            if (streq(line, "file") && !*value) {
                if (m->file_count == MH_MANIFEST_MAX_FILES)
                    return MH_LIMIT;
                f = &files[m->file_count];
                f->name = f->role = f->format = 0;
                f->format_evidence = MH_EVIDENCE_UNKNOWN;
                seen = 0;
                continue;
            }
            if (m->file_count) /* only file blocks follow the first one */
                return MH_MALFORMED;
            continue; /* unknown package key */
        }
        unsigned bit = 0;
        if (streq(line, "name")) {
            bit = 1;
            if (!mh_valid_name(value))
                return MH_MALFORMED;
            f->name = value;
        } else if (streq(line, "role")) {
            bit = 2;
            if (!mh_valid_token(value))
                return MH_MALFORMED;
            f->role = value;
        } else if (streq(line, "format")) {
            bit = 4;
            char *rest = value, *token = next_field(&rest), *evidence = next_field(&rest);
            if (!token || !evidence || *rest || !mh_valid_token(token))
                return MH_MALFORMED;
            if (streq(evidence, "declared"))
                f->format_evidence = MH_EVIDENCE_DECLARED;
            else if (streq(evidence, "inferred"))
                f->format_evidence = MH_EVIDENCE_INFERRED;
            else
                return MH_MALFORMED;
            f->format = token;
        } else if (streq(line, "size")) {
            bit = 8;
            if (!parse_u64(value, &f->size))
                return MH_MALFORMED;
        } else if (streq(line, "sha256")) {
            bit = 16;
            if (!mh_hex_decode(value, mh_strnlen(value, MH_DIGEST_HEX + 1), f->sha256))
                return MH_MALFORMED;
        } else if (streq(line, "end") && !*value) {
            if ((seen & (1 | 2 | 8 | 16)) != (1 | 2 | 8 | 16))
                return MH_MALFORMED;
            for (unsigned j = 0; j < m->file_count; ++j)
                if (!mh_alias_compare(files[j].name, f->name))
                    return MH_MALFORMED;
            ++m->file_count;
            f = 0;
            continue;
        } else {
            continue; /* unknown file key */
        }
        if (seen & bit)
            return MH_MALFORMED;
        seen |= bit;
    }
    if (status < 0 || f || !m->file_count)
        return MH_MALFORMED;
    return MH_OK;
}
