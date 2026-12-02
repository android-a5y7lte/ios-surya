#!/bin/sh
# Build sweetgpu-test for the phone on Linux: clang + ld64.lld, .tbd stubs, ad-hoc signed (as tools/suryablur).
set -e
cd "$(dirname "$0")"
clang -nostdinc -ffreestanding -fno-stack-protector -target arm64-apple-ios16.0 -O2 -I"$(clang -print-resource-dir)/include" \
	-c sweetgpu-test.c -o sweetgpu-test.o
LD64=$(command -v ld64.lld || ls /usr/lib/llvm-*/bin/ld64.lld | tail -1)
"$LD64" -arch arm64 -platform_version ios 16.0 16.0 -adhoc_codesign -o sweetgpu-test \
	sweetgpu-test.o stubs/libSystem.tbd stubs/IOKit.tbd
rm -f sweetgpu-test.o
echo "built $(pwd)/sweetgpu-test"
