#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The maker as one folder a player runs without Python or a compiler: package.sh OUT macos|linux|windows
# OUT/suitmaker holds the scripts, the helpers compiled, and a Python of its own (python/) with NumPy and Pillow. All three
# are put together on a Mac (Apple silicon, for macOS; x86_64 for the others). PYTHON: one with pip, and ziglang (the
# compiler for Linux and Windows). tools/release/release.sh runs it. No links in it: the launcher's updates copy files only.
set -e
MACOS_SHA256=d48c41b0e03bb060c3a87e18b00e4b1947671fb0286fa6c9066e1637f40c82c8
LINUX_SHA256=ff74eb4cbfedf13968cb04545b4626bbcd1c05bf976f7dbaa625cb5143ef44b7
WINDOWS_SHA256=f6cca216a359be84797cabb54149ce5e062afb16cc7567eb7fc51cacb2d86b65
numpy=2.3.5 pillow=11.3.0
[ $# = 2 ] || { echo "usage: package.sh OUT macos|linux|windows" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd) target=$2 PYTHON=${PYTHON:-python3}
mkdir -p "$1"; out=$(cd "$1" && pwd)/suitmaker
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
exe=
case "$target" in
macos)
    CC="cc -arch arm64 -mmacosx-version-min=14.0" CCS=$CC python=aarch64-apple-darwin sha256=$MACOS_SHA256
    wheels="--platform macosx_14_0_arm64 --platform macosx_11_0_arm64" ;;
linux)
    CC="$PYTHON -m ziglang cc -s -target x86_64-linux-gnu.2.28 -Wl,-z,norelro"
    CCS="$PYTHON -m ziglang cc -s -static -target x86_64-linux-musl" python=x86_64-unknown-linux-gnu sha256=$LINUX_SHA256
    wheels="--platform manylinux_2_28_x86_64 --platform manylinux_2_27_x86_64" ;;
windows)
    CC="$PYTHON -m ziglang cc -s -target x86_64-windows-gnu" CCS=$CC exe=.exe
    wheels="--platform win_amd64" ;;
*) echo "package.sh: no system $target" >&2; exit 2 ;;
esac

rm -rf "$out"; mkdir -p "$out/bin"
cd "$here"
cp *.py suits.tsv suits.list suits.pack.gz suits.disc.gz "$out"
mkdir "$out/g"; cp g/*.py "$out/g"
(cd c && $CCS -O2 -o "$out/bin/srt$exe" suit_recipe.c suit_recipe_tool.c suit_joints.c suit_hands.c suit_legs.c body_joints.c -lm)
$CC -O2 -shared -fPIC -o "$out/bin/strap.dylib" ../../runtime/sc2_straps.c -lm
rm -f "$out"/bin/*.pdb "$out"/bin/*.lib

py="$out/python"
if [ "$target" = windows ]; then
    curl -fsSL -o "$t/python.zip" https://www.python.org/ftp/python/3.13.7/python-3.13.7-embed-amd64.zip
    echo "$WINDOWS_SHA256  $t/python.zip" | shasum -a 256 -c - >&2
    mkdir "$py"; unzip -q "$t/python.zip" -d "$py"
    printf 'python313.zip\n.\nsite-packages\n' > "$py/python313._pth"
    site="$py/site-packages"
else
    curl -fsSL -o "$t/python.tgz" "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/cpython-3.13.18+20261215-$python-install_only_stripped.tar.gz"
    echo "$sha256  $t/python.tgz" | shasum -a 256 -c - >&2
    tar xzf "$t/python.tgz" -C "$out"
    lib="$py/lib/python3.13" site="$py/lib/python3.13/site-packages"
    # (only what the maker uses; libpython is inside the program already)
    mv "$py/bin/python3.13" "$t/python3"
    rm -rf "$py/bin" "$py/include" "$py/share" "$py"/lib/libpython* "$py"/lib/tcl* "$py"/lib/tk* "$py"/lib/itcl* "$py"/lib/thread* \
        "$py"/lib/libtcl* "$py"/lib/libtk* "$py/lib/pkgconfig" "$lib/test" "$lib/idlelib" "$lib/tkinter" "$lib/turtledemo" "$lib/ensurepip" \
        "$lib"/config-* "$lib"/lib-dynload/_tkinter* "$site"
    mkdir "$py/bin"; mv "$t/python3" "$py/bin/python3"
fi
"$PYTHON" -m pip -q --disable-pip-version-check download --no-deps --only-binary=:all: $wheels --python-version 3.13 -d "$t/wheels" \
    numpy==$numpy pillow==$pillow
mkdir -p "$site"
for w in "$t"/wheels/*.whl; do unzip -q "$w" -d "$site"; done
rm -rf "$site"/numpy/*/tests "$site"/numpy/*/*/tests "$site"/numpy/tests "$site"/numpy/f2py
find "$out" -name __pycache__ -prune -exec rm -rf {} +
[ -z "$(find "$out" -type l)" ] || { echo "package.sh: links left in $out" >&2; exit 1; }
echo "built $out"
