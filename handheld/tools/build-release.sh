#!/usr/bin/env bash
# Builds the PortMaster package of VoltaSeq for aarch64 handhelds (RG35XX H on muOS, ...):
#
#   dist/VoltaSeq-handheld-<version>-portmaster-aarch64.zip   VoltaSeq.sh + voltaseq/
#
# Needs Linux (or WSL), bash, python3, Zig (`pip install ziglang`, then ZIG="python3 -m ziglang")
# and the SDL2 headers (only the headers: SDL2_INCLUDE=/usr/include/SDL2, or the include/SDL2
# folder of any SDL2 2.x source or development package).
#
#   SDL2_INCLUDE=/usr/include/SDL2 ZIG="python3 -m ziglang" bash handheld/tools/build-release.sh
#
# The program is linked against a small stand-in for libSDL2 that only exists at link time; it is
# not shipped. On the device the firmware's own SDL2 is used. (The same method as Kerf's build.)

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
HANDHELD="$(cd "$HERE/.." && pwd)"

ZIG="${ZIG:-zig}"
OUT="${OUT:-$HANDHELD/dist}"
JOBS="${JOBS:-4}"
SDL2_INCLUDE="${SDL2_INCLUDE:-}"

die() { echo "build-release: $*" >&2; exit 1; }

VERSION="$(sed -n 's/.*kVersion = "\([0-9][0-9.]*\)".*/\1/p' "$HANDHELD/src/main.cpp" | head -n1)"
[ -n "$VERSION" ] || die "cannot read the version from handheld/src/main.cpp"

command -v python3 >/dev/null || die "python3 is needed"
$ZIG version >/dev/null 2>&1 || die "Zig not found (ZIG='$ZIG'). Install it or run: pip install ziglang; ZIG='python3 -m ziglang' $0"
[ -n "$SDL2_INCLUDE" ] && [ -f "$SDL2_INCLUDE/SDL.h" ] || die "SDL.h not found: set SDL2_INCLUDE"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"

# The program: everything but the screenshot tool.
mapfile -t SOURCES < <(cd "$HANDHELD" && ls src/*.cpp kerf/*.cpp | grep -v '/main_shots\.cpp$')

TARGET="aarch64-linux-gnu.2.17"          # old glibc: runs on every firmware
FLAGS="-std=c++20 -O2 -DNDEBUG -Wall -Wextra -Isrc -Ikerf -Ithird_party -I$SDL2_INCLUDE -mcpu=cortex_a53 -DSDL_DISABLE_IMMINTRIN_H"
OBJDIR="$WORK/obj"
mkdir -p "$OBJDIR"

compile_one() {
    local src="$1"
    local obj="$OBJDIR/$(echo "$src" | tr '/' '_').o"
    echo "  $src"
    ( cd "$HANDHELD" && $ZIG c++ -target "$TARGET" $FLAGS -c "$src" -o "$obj" )
}
export -f compile_one
export TARGET FLAGS OBJDIR HANDHELD ZIG

echo "== PortMaster aarch64"
printf '%s\n' "${SOURCES[@]}" | xargs -P "$JOBS" -I{} bash -c 'compile_one "$@"' _ {}

OBJS=()
for f in "${SOURCES[@]}"; do OBJS+=("$OBJDIR/$(echo "$f" | tr '/' '_').o"); done

# The SDL functions the program uses, read from the object files, so the stand-in always matches.
python3 - "${OBJS[@]}" > "$WORK/sdl-symbols.txt" <<'PY'
import struct, sys
names = set()
for path in sys.argv[1:]:
    d = open(path, "rb").read()
    assert d[:4] == b"\x7fELF" and d[4] == 2, path + ": not a 64-bit ELF object"
    shoff, = struct.unpack_from("<Q", d, 0x28)
    shentsize, shnum = struct.unpack_from("<HH", d, 0x3A)
    sections = [struct.unpack_from("<IIQQQQIIQQ", d, shoff + i * shentsize) for i in range(shnum)]
    for (name, typ, flags, addr, off, size, link, info, align, entsize) in sections:
        if typ != 2:
            continue
        stroff = sections[link][4]
        for i in range(size // 24):
            st_name, st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from("<IBBHQQ", d, off + i * 24)
            if st_shndx == 0 and st_name:
                end = d.index(b"\0", stroff + st_name)
                sym = d[stroff + st_name:end].decode()
                if sym.startswith("SDL_"):
                    names.add(sym)
print("\n".join(sorted(names)))
PY

{ echo "/* link-time stand-in for libSDL2, not shipped */"
  while read -r s; do echo "void $s(void) {}"; done < "$WORK/sdl-symbols.txt"; } > "$WORK/sdl_stub.c"
$ZIG cc -target "$TARGET" -shared -fPIC -Wl,-soname,libSDL2-2.0.so.0 "$WORK/sdl_stub.c" -o "$WORK/libSDL2-2.0.so.0"
echo "   $(wc -l < "$WORK/sdl-symbols.txt") SDL functions used"

PKG="$WORK/pkg"
mkdir -p "$PKG/voltaseq/projects" "$PKG/voltaseq/licenses"
$ZIG c++ -target "$TARGET" -mcpu=cortex_a53 "${OBJS[@]}" -o "$PKG/voltaseq/voltaseq.aarch64" \
    -L"$WORK" -l:libSDL2-2.0.so.0 -lpthread -s

# Unix line endings for everything that is text.
unix_text() { python3 -c 'import sys; d=open(sys.argv[1],"rb").read().decode("utf-8-sig").replace("\r\n","\n"); open(sys.argv[2],"wb").write(d.encode())' "$1" "$2"; }

unix_text "$HANDHELD/portmaster/VoltaSeq.sh" "$PKG/VoltaSeq.sh"
for f in port.json gameinfo.xml README.md; do unix_text "$HANDHELD/portmaster/$f" "$PKG/voltaseq/$f"; done
cp "$HANDHELD/portmaster/screenshot.png" "$PKG/voltaseq/screenshot.png"
for f in "$HANDHELD"/third_party/licenses/*.txt; do unix_text "$f" "$PKG/voltaseq/licenses/$(basename "$f")"; done

NAME="VoltaSeq-handheld-$VERSION-portmaster-aarch64"
python3 - "$OUT/$NAME.zip" "$PKG" <<'PY'
import os, sys, time, zipfile
zip_path, root = sys.argv[1], sys.argv[2]
stamp = time.gmtime(int(os.environ.get("SOURCE_DATE_EPOCH", time.time())))[:6]
executable = {"VoltaSeq.sh", "voltaseq/voltaseq.aarch64"}
with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for folder, dirs, files in sorted(os.walk(root)):
        dirs.sort()
        rel_dir = os.path.relpath(folder, root).replace(os.sep, "/")
        if not files and rel_dir != ".":
            info = zipfile.ZipInfo(rel_dir + "/", stamp)        # keeps the empty projects/ folder
            info.external_attr = (0o40755 << 16) | 0x10
            z.writestr(info, b"")
        for f in sorted(files):
            name = f if rel_dir == "." else rel_dir + "/" + f
            info = zipfile.ZipInfo(name, stamp)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = ((0o755 if name in executable else 0o644) | 0o100000) << 16
            z.writestr(info, open(os.path.join(folder, f), "rb").read())
PY

echo "   -> $OUT/$NAME.zip"
( cd "$OUT" && sha256sum "$NAME.zip" )
