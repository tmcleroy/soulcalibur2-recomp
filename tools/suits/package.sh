#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The maker as one folder a player runs without Python or a compiler:
#   package.sh OUT                 for the Mac it runs on (PYTHON: one with numpy, pillow, pyinstaller)
#   package.sh OUT linux|windows   for x86_64, put together on any system (PYTHON: one with pip and ziglang): a Python of its own
#                                  beside the scripts, OUT/suitmaker/python
set -e
WINDOWS_SHA256=f6cca216a359be84797cabb54149ce5e062afb16cc7567eb7fc51cacb2d86b65
LINUX_SHA256=ff74eb4cbfedf13968cb04545b4626bbcd1c05bf976f7dbaa625cb5143ef44b7
here=$(cd "$(dirname "$0")" && pwd); out=$1; PYTHON=${PYTHON:-python3}; CC=${CC:-cc}; t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
mkdir -p "$t/data/bin" "$out"; out=$(cd "$out" && pwd); cd "$here"
target=$2; case "$target" in
linux) CC="$PYTHON -m ziglang cc -s -target x86_64-linux-gnu.2.28 -Wl,-z,norelro"; CCS="$PYTHON -m ziglang cc -s -static -target x86_64-linux-musl"; exe= ;;
windows) CC="$PYTHON -m ziglang cc -s -target x86_64-windows-gnu"; exe=.exe ;;
esac
cp *.py *.tsv suits.list suits.pack.gz suits.disc.gz "$t/data"; cp -R g "$t/data/g"
(cd c && ${CCS:-$CC} -O2 -o "$t/data/bin/srt$exe" suit_recipe.c suit_recipe_tool.c suit_joints.c suit_hands.c suit_legs.c body_joints.c -lm && $CC -O2 -shared -fPIC -o "$t/data/bin/strap.dylib" ../../../runtime/sc2_straps.c -lm)
if [ -n "$target" ]; then
    rm -f "$t"/data/bin/*.pdb "$t"/data/bin/*.lib; rm -rf "$out/suitmaker"; mv "$t/data" "$out/suitmaker"; py="$out/suitmaker/python"; mkdir -p "$py" "$t/wheels"
    v=3.13.7; numpy=2.3.5; pillow=11.3.0
    if [ "$target" = windows ]; then
        curl -fsSL -o "$t/python.zip" "https://www.python.org/ftp/python/$v/python-$v-embed-amd64.zip"
        echo "$WINDOWS_SHA256  $t/python.zip" | shasum -a 256 -c - ; unzip -q "$t/python.zip" -d "$py"
        printf 'python313.zip\n.\nsite-packages\n' > "$py/python313._pth"; site="$py/site-packages"; plat="--platform win_amd64"
    else
        curl -fsSL -o "$t/python.tgz" "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/cpython-3.13.18+20261215-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz"
        echo "$LINUX_SHA256  $t/python.tgz" | shasum -a 256 -c - ; tar xzf "$t/python.tgz" -C "$out/suitmaker"
        site="$py/lib/python3.13/site-packages"; plat="--platform manylinux_2_28_x86_64 --platform manylinux_2_27_x86_64"
        (cd "$py" && rm -rf include share lib/tcl* lib/tk* lib/itcl* lib/thread* lib/pkgconfig lib/python3.13/test lib/python3.13/idlelib lib/python3.13/tkinter lib/python3.13/ensurepip lib/python3.13/site-packages/pip* lib/python3.13/config-* bin/idle* bin/pip* bin/pydoc* bin/2to3*)
    fi
    # (one program and no links: the launcher's updates list files only. libpython is inside the program already)
    if [ "$target" = linux ]; then
        mv "$py/bin/python3.13" "$t/python3"; rm -rf "$py/bin" "$py"/lib/libpython*; mkdir "$py/bin"; mv "$t/python3" "$py/bin/python3"
        [ -z "$(find "$py" -type l)" ] || { echo "links left in $py" >&2; exit 1; }
    fi
    "$PYTHON" -m pip -q download --no-deps --only-binary=:all: $plat --python-version 3.13 -d "$t/wheels" numpy==$numpy pillow==$pillow
    mkdir -p "$site"; for w in "$t"/wheels/*.whl; do unzip -q "$w" -d "$site"; done; rm -rf "$site"/numpy/*/tests "$site"/numpy/tests "$site"/numpy/f2py
    exit 0
fi
"$PYTHON" -m PyInstaller --noconfirm --log-level WARN --onedir --console --name suitmaker --distpath "$out" --workpath "$t/work" --specpath "$t" \
  --add-data "$t/data:." --hidden-import runpy --hidden-import ctypes --hidden-import pickle --hidden-import PIL.Image --hidden-import PIL.ImageDraw --hidden-import PIL.ImageFont \
  --collect-submodules numpy.linalg --exclude-module tkinter --exclude-module matplotlib --exclude-module scipy make_suits.py
