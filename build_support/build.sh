#!/bin/sh
# Builds the pinned host genmodule and prints its path for hosted.mk.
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
        SRCDIR="$work/aros" GENINCDIR=. HOST_CC=cc HOST_CFLAGS=-O2 >&2
    mv "$genmodule.tmp" "$genmodule"
fi

printf "%s\n" "$genmodule"
