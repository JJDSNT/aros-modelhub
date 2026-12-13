/* Host unit tests of the portable catalog core. Build with sanitizers:
 * make check-host */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/core/core.h"
#include "../common/sha256_vectors.h"

static int failures;
#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            ++failures;                                                      \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, \
                    #condition);                                             \
        }                                                                    \
    } while (0)

static void *host_alloc(size_t bytes, void *context)
{
    (void)context;
    return calloc(1, bytes);
}

static void host_free(void *memory, void *context)
{
    (void)context;
    free(memory);
}

static const struct mh_alloc allocator = {host_alloc, host_free, NULL};

static void digest_of(const char *text, uint8_t digest[MH_DIGEST_BYTES])
{
    mh_sha256(text, strlen(text), digest);
}

/* Parses a copy, as the parser works in place. */
static int parse_manifest_text(const char *text, size_t length)
{
    static struct mh_file files[MH_MANIFEST_MAX_FILES];
    struct mh_manifest m;
    char *copy = malloc(length + 1);
    memcpy(copy, text, length);
    int status = mh_manifest_parse(copy, length, &m, files);
    free(copy);
    return status;
}

static int parse_manifest(const char *text)
{
    return parse_manifest_text(text, strlen(text));
}

static void test_validation(void)
{
    CHECK(mh_valid_alias("qwen2.5-0.5b"));
    CHECK(mh_valid_alias("Piper_Faber+pt"));
    CHECK(!mh_valid_alias(""));
    CHECK(!mh_valid_alias("-x"));
    CHECK(!mh_valid_alias("a b"));
    CHECK(!mh_valid_alias("a:b"));
    CHECK(!mh_valid_alias("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    CHECK(mh_valid_name("pt_BR-faber-medium.onnx.json"));
    CHECK(mh_valid_name("modelo ação.gguf"));
    CHECK(!mh_valid_name(".."));
    CHECK(!mh_valid_name("."));
    CHECK(!mh_valid_name("a/b"));
    CHECK(!mh_valid_name("Work:x"));
    CHECK(!mh_valid_name("/abs"));
    CHECK(!mh_valid_name("x."));
    CHECK(!mh_valid_name(" x"));
    CHECK(!mh_valid_name("a\tb"));
    CHECK(!mh_valid_name("\xc0\x80"));         /* overlong NUL */
    CHECK(!mh_valid_name("\xed\xa0\x80"));     /* surrogate */
    CHECK(!mh_valid_name("\xc2\x85"));         /* C1 control */
    CHECK(!mh_valid_name("\xe2\x82"));         /* truncated */
    CHECK(mh_valid_token("weights"));
    CHECK(!mh_valid_token("Weights"));
    CHECK(!mh_valid_token(""));
    CHECK(mh_valid_value("Apache-2.0"));
    CHECK(!mh_valid_value(" lead"));
    CHECK(!mh_valid_value("trail "));
    CHECK(!mh_valid_value("line\nbreak"));
    CHECK(mh_valid_path("Work:Models/a b.gguf"));
    const uint8_t gguf[] = {'G', 'G', 'U', 'F', 3, 0, 0, 0};
    const uint8_t ort[] = {0x18, 0, 0, 0, 'O', 'R', 'T', 'M'};
    const uint8_t other[] = {0x08, 0x07, 0x12, 0x00, 0, 0, 0, 0};
    CHECK(mh_infer_format(gguf, sizeof gguf) && !strcmp(mh_infer_format(gguf, sizeof gguf), "gguf"));
    CHECK(mh_infer_format(ort, sizeof ort) && !strcmp(mh_infer_format(ort, sizeof ort), "ort"));
    CHECK(!mh_infer_format(other, sizeof other));
    CHECK(!mh_infer_format(gguf, 3));
}

static const char golden[] =
    "modelhub-manifest 1\n"
    "modality speech-synthesis\n"
    "license MIT\n"
    "file\n"
    "name voice.onnx\n"
    "role weights\n"
    "format onnx declared\n"
    "size 4294967301\n"
    "sha256 ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n"
    "end\n"
    "file\n"
    "name voice.onnx.json\n"
    "role config\n"
    "size 0\n"
    "sha256 e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\n"
    "end\n";

static void sample_manifest(struct mh_manifest *m, struct mh_file files[2])
{
    memset(files, 0, 2 * sizeof(files[0]));
    files[0].name = "voice.onnx";
    files[0].role = "weights";
    files[0].format = "onnx";
    files[0].format_evidence = MH_EVIDENCE_DECLARED;
    files[0].size = 4294967301ull; /* over 4 GiB */
    digest_of("abc", files[0].sha256);
    files[1].name = "voice.onnx.json";
    files[1].role = "config";
    files[1].size = 0;
    digest_of("", files[1].sha256);
    m->modality = "speech-synthesis";
    m->license = "MIT";
    m->provenance = NULL;
    m->file_count = 2;
    m->files = files;
}

static void test_manifest(void)
{
    struct mh_file files[2];
    struct mh_manifest m;
    sample_manifest(&m, files);
    char buffer[2048];
    const size_t length = mh_manifest_write(&m, buffer, sizeof buffer);
    CHECK(length == strlen(golden) && !memcmp(buffer, golden, length));
    CHECK(mh_manifest_write(&m, NULL, 0) == length);

    static struct mh_file parsed[MH_MANIFEST_MAX_FILES];
    struct mh_manifest back;
    CHECK(mh_manifest_parse(buffer, length, &back, parsed) == MH_OK);
    CHECK(back.file_count == 2 && back.files[0].size == 4294967301ull);
    CHECK(!strcmp(back.files[1].name, "voice.onnx.json") && !back.files[1].format);
    CHECK(back.files[0].format_evidence == MH_EVIDENCE_DECLARED);
    CHECK(!back.provenance && !strcmp(back.modality, "speech-synthesis"));
    char again[2048];
    CHECK(mh_manifest_write(&back, again, sizeof again) == length && !memcmp(again, golden, length));

    /* Invalid manifests are not written. */
    files[1].name = "VOICE.ONNX"; /* duplicate under case folding */
    CHECK(mh_manifest_write(&m, buffer, sizeof buffer) == 0);
    files[1].name = "../x";
    CHECK(mh_manifest_validate(&m) == MH_INVALID);
    files[1].name = "voice.onnx.json";
    files[1].format_evidence = MH_EVIDENCE_INFERRED; /* without a format */
    CHECK(mh_manifest_validate(&m) == MH_INVALID);
    files[1].format_evidence = MH_EVIDENCE_UNKNOWN;
    m.file_count = 0;
    CHECK(mh_manifest_validate(&m) == MH_INVALID);
}

static void test_manifest_rejections(void)
{
    const char *file = "file\nname a.gguf\nrole weights\nsize 1\nsha256 "
                       "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\nend\n";
    char text[4096];
    snprintf(text, sizeof text, "modelhub-manifest 1\nfuture-key x\n%sfile\nname b\nrole config\n"
             "size 0\nfuture-file-key y\nsha256 "
             "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\nend\n", file);
    CHECK(parse_manifest(text) == MH_OK); /* unknown keys tolerated */
    snprintf(text, sizeof text, "modelhub-manifest 2\n%s", file);
    CHECK(parse_manifest(text) == MH_UNSUPPORTED);
    snprintf(text, sizeof text, "modelhub-manifest 01\n%s", file);
    CHECK(parse_manifest(text) == MH_MALFORMED);
    snprintf(text, sizeof text, "modelhub-index 1\n%s", file);
    CHECK(parse_manifest(text) == MH_MALFORMED);
    CHECK(parse_manifest("modelhub-manifest 1\n") == MH_MALFORMED); /* no files */
    snprintf(text, sizeof text, "modelhub-manifest 1\n%s%s", file, file);
    CHECK(parse_manifest(text) == MH_MALFORMED); /* duplicate name */
    snprintf(text, sizeof text, "modelhub-manifest 1\n%s", file);
    text[strlen(text) - 1] = 0;                  /* no final newline */
    CHECK(parse_manifest(text) == MH_MALFORMED);
    CHECK(parse_manifest("modelhub-manifest 1\nfile\nname ../a\nrole weights\nsize 1\nsha256 "
                         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\nend\n") ==
          MH_MALFORMED);
    CHECK(parse_manifest("modelhub-manifest 1\nfile\nname Work:a\nrole weights\nsize 1\nsha256 "
                         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\nend\n") ==
          MH_MALFORMED);
    CHECK(parse_manifest("modelhub-manifest 1\nfile\nname a\nrole weights\nsize 18446744073709551616\n"
                         "sha256 e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\nend\n") ==
          MH_MALFORMED); /* size overflow */
    CHECK(parse_manifest("modelhub-manifest 1\nfile\nname a\nrole weights\nsize 1\nsha256 "
                         "E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855\nend\n") ==
          MH_MALFORMED); /* canonical lowercase hex */
    CHECK(parse_manifest("modelhub-manifest 1\nfile\nname a\nrole weights\nsize 1\nsize 2\nsha256 "
                         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\nend\n") ==
          MH_MALFORMED); /* duplicate key */
    CHECK(parse_manifest("modelhub-manifest 1\nfile\nname a\nrole weights\nsize 1\nend\n") ==
          MH_MALFORMED); /* no digest */
    CHECK(parse_manifest("modelhub-manifest 1\nfile\nname a\r\nrole weights\nsize 1\nsha256 "
                         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\nend\n") ==
          MH_MALFORMED); /* CR */
    snprintf(text, sizeof text, "modelhub-manifest 1\n%slicense MIT\n", file);
    CHECK(parse_manifest(text) == MH_MALFORMED); /* package key after files */
    snprintf(text, sizeof text, "modelhub-manifest 1\n%s", file);
    text[25] = 0;                                /* NUL inside */
    CHECK(parse_manifest_text(text, strlen(file) + 20) == MH_MALFORMED);

    /* Bounds. */
    size_t big = MH_MANIFEST_MAX_BYTES + 1;
    char *large = malloc(big + 1);
    memset(large, 'x', big);
    large[big] = 0;
    CHECK(parse_manifest_text(large, big) == MH_LIMIT);
    free(large);
    size_t count = MH_MANIFEST_MAX_FILES + 1, used = 0, capacity = count * 128 + 64;
    char *many = malloc(capacity);
    used += (size_t)snprintf(many + used, capacity - used, "modelhub-manifest 1\n");
    for (size_t i = 0; i < count; ++i)
        used += (size_t)snprintf(many + used, capacity - used,
                                 "file\nname f%zu\nrole weights\nsize 1\nsha256 "
                                 "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\nend\n",
                                 i);
    CHECK(used < MH_MANIFEST_MAX_BYTES);
    CHECK(parse_manifest_text(many, used) == MH_LIMIT);
    free(many);
}

/* Rewrites an index text with a valid checksum, for structural tests. */
static size_t with_checksum(const char *body, char *out, size_t capacity)
{
    uint8_t digest[MH_DIGEST_BYTES];
    char hex[MH_DIGEST_HEX + 1];
    mh_sha256(body, strlen(body), digest);
    mh_hex_encode(digest, hex);
    return (size_t)snprintf(out, capacity, "%schecksum %s\n", body, hex);
}

static int parse_index_body(const char *body)
{
    char text[8192];
    const size_t length = with_checksum(body, text, sizeof text);
    struct mh_index index;
    const int status = mh_index_parse(text, length, &allocator, &index);
    mh_index_free(&index, &allocator);
    return status;
}

static void test_index(void)
{
    struct mh_index empty, one, two, three, parsed;
    mh_index_init(&empty);
    struct mh_package_rec package = {{0}, "local-reference", {17000, 60, 25}};
    digest_of("package-a", package.id);
    struct mh_location_rec locations[2];
    memset(locations, 0, sizeof locations);
    digest_of("abc", locations[0].artifact);
    locations[0].size = 3;
    locations[0].date = (struct mh_date){17000, 59, 1};
    locations[0].integrity = MH_INTEGRITY_VERIFIED;
    locations[0].verified = (struct mh_date){17000, 60, 25};
    locations[0].path = "Work:Models/voice.onnx";
    locations[1] = locations[0];
    digest_of("", locations[1].artifact);
    locations[1].size = 0;
    locations[1].path = "Work:Models/voice.onnx.json";

    struct mh_change change = {&package, "Piper", package.id, 0, 2, locations};
    CHECK(mh_index_apply(&empty, &change, &allocator, &one) == MH_OK);
    CHECK(one.generation == 1 && one.package_count == 1 && one.alias_count == 1 &&
          one.location_count == 2);
    CHECK(mh_digest_compare(one.locations[0].artifact, one.locations[1].artifact) < 0);

    /* A second package and alias; the same name in another case conflicts. */
    struct mh_package_rec other = package;
    digest_of("package-b", other.id);
    struct mh_change add = {&other, "piper", other.id, 0, 0, NULL};
    CHECK(mh_index_apply(&one, &add, &allocator, &two) == MH_EXISTS);
    add.alias = "qwen";
    CHECK(mh_index_apply(&one, &add, &allocator, &two) == MH_OK);
    CHECK(two.package_count == 2 && two.alias_count == 2 && two.generation == 2);
    CHECK(mh_index_find_alias(&two, "QWEN") >= 0 && mh_index_find_alias(&two, "none") < 0);

    /* Replace an alias and update a location. */
    struct mh_location_rec moved = locations[0];
    moved.path = "Data:voice.onnx";
    moved.integrity = MH_INTEGRITY_MISMATCH;
    struct mh_change replace = {NULL, "PIPER", other.id, MH_CHANGE_REPLACE_ALIAS, 1, &moved};
    CHECK(mh_index_apply(&two, &replace, &allocator, &three) == MH_OK);
    const int a = mh_index_find_alias(&three, "piper");
    CHECK(a >= 0 && !mh_digest_compare(three.aliases[a].package, other.id));
    const int l = mh_index_find_location(&three, moved.artifact);
    CHECK(l >= 0 && !strcmp(three.locations[l].path, "Data:voice.onnx") &&
          three.location_count == 2);
    struct mh_change dangling = {NULL, "x", (const uint8_t *)"\1\2\3\4\5\6\7\10\11\12\13\14\15\16"
                                 "\17\20\21\22\23\24\25\26\27\30\31\32\33\34\35\36\37\40", 0, 0, NULL};
    struct mh_index unused;
    CHECK(mh_index_apply(&three, &dangling, &allocator, &unused) == MH_NOT_FOUND);

    /* Write, parse back and write again: identical text. */
    const size_t length = mh_index_write(&three, NULL, 0);
    char *text = malloc(length), *copy = malloc(length), *again = malloc(length);
    CHECK(mh_index_write(&three, text, length) == length);
    memcpy(copy, text, length);
    CHECK(mh_index_parse(copy, length, &allocator, &parsed) == MH_OK);
    CHECK(parsed.generation == 3 && parsed.alias_count == 2 && parsed.location_count == 2);
    CHECK(mh_index_write(&parsed, again, length) == length && !memcmp(text, again, length));

    /* Any changed byte breaks the checksum. */
    for (size_t i = 0; i < length; i += 7) {
        memcpy(copy, text, length);
        copy[i] ^= 1;
        struct mh_index broken;
        CHECK(mh_index_parse(copy, length, &allocator, &broken) != MH_OK);
    }
    memcpy(copy, text, length);
    struct mh_index truncated;
    CHECK(mh_index_parse(copy, length - 10, &allocator, &truncated) == MH_MALFORMED);
    free(text);
    free(copy);
    free(again);
    mh_index_free(&parsed, &allocator);
    mh_index_free(&one, &allocator);
    mh_index_free(&two, &allocator);
    mh_index_free(&three, &allocator);

    /* Structure, with valid checksums. */
    const char *pa = "4af10bc2bdff9a8a51d5b4a2d6a0b5b6b9d8f0b1a4a7c2d1e0f3a6b9c8d7e6f5";
    const char *pb = "5af10bc2bdff9a8a51d5b4a2d6a0b5b6b9d8f0b1a4a7c2d1e0f3a6b9c8d7e6f5";
    char body[2048];
    snprintf(body, sizeof body, "modelhub-index 1\ngeneration 4\npackage %s local-reference 1 2 3\n"
             "future-record anything\nalias %s m\n", pa, pa);
    CHECK(parse_index_body(body) == MH_OK);
    snprintf(body, sizeof body, "modelhub-index 2\ngeneration 4\n");
    CHECK(parse_index_body(body) == MH_UNSUPPORTED);
    CHECK(parse_index_body("modelhub-index 1\ngeneration 0\n") == MH_MALFORMED);
    CHECK(parse_index_body("modelhub-index 1\n") == MH_MALFORMED);
    snprintf(body, sizeof body, "modelhub-index 1\ngeneration 1\npackage %s local-reference 1 2 3\n"
             "package %s local-reference 1 2 3\n", pb, pa);
    CHECK(parse_index_body(body) == MH_MALFORMED); /* unsorted */
    snprintf(body, sizeof body, "modelhub-index 1\ngeneration 1\npackage %s local-reference 1 2 3\n"
             "package %s local-reference 1 2 3\n", pa, pa);
    CHECK(parse_index_body(body) == MH_MALFORMED); /* duplicate */
    snprintf(body, sizeof body, "modelhub-index 1\ngeneration 1\nalias %s m\n", pa);
    CHECK(parse_index_body(body) == MH_MALFORMED); /* alias to unknown package */
    snprintf(body, sizeof body, "modelhub-index 1\ngeneration 1\npackage %s local-reference 1 2 3\n"
             "alias %s M\nalias %s m\n", pa, pa, pa);
    CHECK(parse_index_body(body) == MH_MALFORMED); /* aliases equal under folding */
    snprintf(body, sizeof body, "modelhub-index 1\ngeneration 1\nlocation %s 5 1 2 3 checked 1 2 3 A:b\n",
             pa);
    CHECK(parse_index_body(body) == MH_MALFORMED); /* integrity token */
    snprintf(body, sizeof body, "modelhub-index 1\ngeneration 1\nlocation %s 5 1 2 3 verified 1 2 3 Work:a b\n",
             pa);
    CHECK(parse_index_body(body) == MH_OK);        /* path keeps spaces */
    snprintf(body, sizeof body, "modelhub-index 1\ngeneration 1\nlocation %s 5 1 2 4294967296 verified 1 2 3 A:b\n",
             pa);
    CHECK(parse_index_body(body) == MH_MALFORMED); /* tick overflow */
    char raw[] = "modelhub-index 1\ngeneration 1\nchecksum 0000000000000000000000000000000000000000000000000000000000000000\n";
    struct mh_index bad;
    CHECK(mh_index_parse(raw, strlen(raw), &allocator, &bad) == MH_MALFORMED);
}

int main(void)
{
    CHECK(mh_check_sha256_vectors() == 0);
    test_validation();
    test_manifest();
    test_manifest_rejections();
    test_index();
    if (failures) {
        printf("core_test: %d failures\n", failures);
        return 1;
    }
    printf("core_test=pass\n");
    return 0;
}
