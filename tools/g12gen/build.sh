#!/bin/bash
# tools/g12gen/build.sh HAKIOS_METAL_DIR [OUT.h]: build g12gen against a scratch copy of hakios-metal whose FakeGpu
# starts its iovas at G12_TARGET_VA, run it, write the header (default iokit-ready SweetG12Stream.h here).
set -euo pipefail
SRC=${1:?usage: tools/g12gen/build.sh HAKIOS_METAL_DIR [OUT.h]}
OUT=$(realpath -m "${2:-SweetG12Stream.h}")
HERE=$(dirname "$(realpath "$0")")
W=$(mktemp -d)
cp -r "$SRC"/. "$W"/
sed -i 's/uint64_t nextIova_ = 0x100000000ull;/uint64_t nextIova_ = G12_TARGET_VA;/' "$W/include/hakios-metal/fake_gpu.hpp"
grep -q 'nextIova_ = G12_TARGET_VA' "$W/include/hakios-metal/fake_gpu.hpp"
mkdir -p "$W/g12"
cp "$HERE/g12gen.cpp" "$W/g12/"
cd "$W"
c++ -O1 -std=c++17 -DG12_TARGET_VA=0x40040000ull -Iinclude -pthread -o g12/g12gen g12/g12gen.cpp \
	src/pm4.cpp src/gpu.cpp src/command.cpp src/compute.cpp src/texture.cpp src/render.cpp src/link.cpp \
	src/compiler.cpp src/metallib.cpp src/c_api.cpp src/fake_gpu.cpp
g12/g12gen "$OUT"
rm -rf "$W"
