#!/bin/sh
# Build the phone helpers on Linux: theos iOS SDK, clang + ld64.lld, ad-hoc signed.
# Except for sweet-wlan.c (surya: finds the en0 service ID), the .c files here are unmodified from lopro104/hakios_kernel_google_sunfish
# (branch ios-sunfish, 12fd53b, userland/net).
set -e
cd "$(dirname "$0")"
SDK=${SDK:-$HOME/theos/sdks/iPhoneOS16.5.sdk}
for t in sweet-ifnamer sweet-wifi-client sweet-wlan sweet-scget; do
	clang -target arm64-apple-ios16.0 -isysroot "$SDK" -O2 -fuse-ld=lld -Wl,-adhoc_codesign \
		-framework CoreFoundation -framework SystemConfiguration -o $t $t.c
	# wifid answers only clients entitled for it
	[ $t != sweet-wifi-client ] || "${LDID:-$HOME/theos/toolchain/linux/iphone/bin/ldid}" -Swifi-client.entitlements $t
	echo "built $(pwd)/$t"
done
