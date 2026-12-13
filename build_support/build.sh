#!/bin/sh
# Builds passarela.library, its Shell command and the AROS test clients for
# hosted x86_64 with the qualified pair (AROS_SDK, default ~/aros-sdk/
# hosted-x86_64/current). Output: .passarela-build/hosted-x86_64/stage.
set -eu

root=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
sdk=$(realpath "${AROS_SDK:-$HOME/aros-sdk/hosted-x86_64/current}")
cc=$sdk/bin/x86_64-aros-gcc
dev=$sdk/guest/Developer
for required in "$cc" "$dev/lib/libautoinit.a" "$dev/lib/libmbedcrypto.a" \
    "$dev/include/proto/dos64.h" "$sdk/pair.json"; do
    [ -e "$required" ] || { echo "missing pair component: $required" >&2; exit 1; }
done

build=$root/.passarela-build
downloads=$build/downloads
work=$build/work
out=$build/hosted-x86_64
stage=$out/stage
generated=$out/generated
objects=$out/objects

# Pinned host genmodule from the AROS revision of the pair.
line=$(awk -F '\t' '$1 == "aros"' "$root/ports/sources.tsv")
archive=$(printf '%s' "$line" | cut -f2)
url=$(printf '%s' "$line" | cut -f3)
sum=$(printf '%s' "$line" | cut -f4)
mkdir -p "$downloads" "$work"
if [ ! -f "$downloads/$archive" ]; then
    curl -sSfL -o "$downloads/$archive.part" "$url"
    mv "$downloads/$archive.part" "$downloads/$archive"
fi
echo "$sum  $downloads/$archive" | sha256sum -c --quiet
genmodule=$work/genmodule-$sum
if [ ! -x "$genmodule" ]; then
    rm -rf "$work/aros"
    mkdir -p "$work/aros"
    top=$(tar tzf "$downloads/$archive" | head -1 | cut -d/ -f1)
    tar xzf "$downloads/$archive" -C "$work/aros" --strip-components=1 \
        "$top/tools/genmodule" "$top/LICENSE"
    make -s -C "$work/aros/tools/genmodule" GENMODULE="$genmodule.tmp" \
        SRCDIR="$work/aros" GENINCDIR=. HOST_CC=cc HOST_CFLAGS=-O2
    mv "$genmodule.tmp" "$genmodule"
fi

rm -rf "$out"
mkdir -p "$generated" "$objects" "$stage/Libs" "$stage/C" \
    "$stage/Developer/include/libraries" "$stage/Developer/include/proto" \
    "$stage/Developer/include/clib" "$stage/Developer/include/defines" \
    "$stage/Developer/include/inline"
inc=$stage/Developer/include
cp "$root/include/libraries/passarela.h" "$inc/libraries/"
conf=$root/src/passarela.conf
"$genmodule" -c "$conf" -d "$generated" writefiles passarela library
"$genmodule" -c "$conf" -d "$generated" writelibdefs passarela library
"$genmodule" -c "$conf" -d "$inc" writeincludes passarela library

# inference.library interface for the optional engine adapter and the consumer
# helper (E2): the definition files pinned in ports/inference, from aros-inference.
engine=$out/engine-include
mkdir -p "$engine/libraries" "$engine/proto" "$engine/clib" "$engine/defines" "$engine/inline"
(cd "$root/ports/inference" && sha256sum -c --quiet SHA256SUMS)
cp "$root/ports/inference/libraries/inference.h" "$engine/libraries/"
"$genmodule" -c "$root/ports/inference/inference.conf" -d "$engine" writeincludes inference library

warnings="-Wall -Wextra -Werror -Wno-pointer-sign"
flags="-std=gnu11 -O2 -fno-pic -fno-pie -Wa,-mrelax-relocations=no"
for part in start end; do
    "$cc" $flags -I"$inc" -I"$dev/include" -I"$generated" -include passarela_libdefs.h \
        -c "$generated/passarela_$part.c" -o "$objects/$part.o"
done
for source in core/text core/manifest core/index aros/sha256_mbedtls aros/library aros/engine; do
    name=$(echo "$source" | tr / -)
    "$cc" $flags $warnings -I"$inc" -I"$dev/include" -I"$engine" -I"$generated" \
        -include passarela_libdefs.h -c "$root/src/$source.c" -o "$objects/$name.o"
done
"$cc" -nostartfiles -L"$dev/lib" "$objects/start.o" "$objects/core-text.o" \
    "$objects/core-manifest.o" "$objects/core-index.o" "$objects/aros-sha256_mbedtls.o" \
    "$objects/aros-library.o" "$objects/aros-engine.o" "$objects/end.o" "$dev/lib/libmbedcrypto.a" \
    -ldos64 -lutility "$dev/lib/libautoinit.a" \
    "-Wl,-Map,$out/passarela.map" -o "$stage/Libs/passarela.library"

# Clients link against the staged SDK headers only.
client() {
    "$cc" --sysroot="$dev" $flags $warnings -Wno-missing-field-initializers -I"$inc" -I"$dev/include" -L"$dev/lib" "$@"
}
client "$root/src/cli/passarela.c" -o "$stage/C/Passarela"
# E3: native Zune/MUI viewer.
mkdir -p "$stage/Tools"
client "$root/src/gui/passarela_gui.c" -o "$stage/Tools/Passarela"
# Consumer path helper: Developer/include/passarela/inference.h, -lpasinference.
mkdir -p "$inc/passarela" "$stage/Developer/lib"
cp "$root/include/passarela/inference.h" "$inc/passarela/"
client -I"$engine" -c "$root/src/client/inference.c" -o "$objects/client-inference.o"
"$sdk/bin/x86_64-aros-ar" rcs "$stage/Developer/lib/libpasinference.a" "$objects/client-inference.o"
client -I"$engine" "$root/tests/aros/pasinfer.c" -L"$stage/Developer/lib" -lpasinference \
    -o "$stage/C/pasinfer"
client "$root/tests/aros/pascheck.c" "$root/src/core/text.c" "$root/src/core/index.c" \
    "$root/src/aros/sha256_mbedtls.c" \
    -lmbedcrypto -o "$stage/C/pascheck"

{
    echo "pair $sdk"
    echo "pair.json $(sha256sum "$sdk/pair.json" | cut -d' ' -f1)"
    echo "genmodule $sum"
    echo "inference-interface $(cat "$root/ports/inference/SOURCE")"
    echo "source $(git -C "$root" describe --always --dirty 2>/dev/null || echo unknown)"
    (cd "$stage" && find . -type f | sort | xargs sha256sum)
} > "$out/build-manifest.txt"
echo "Artifacts: $stage"
