#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

DRIVERKIT_SDK="$(xcrun --sdk driverkit --show-sdk-path)"
DRIVERKIT_VERSION="${RECON_DRIVERKIT_VERSION:-25.0}"
ARCH="${RECON_DRIVERKIT_ARCH:-arm64}"
BUILD_DIR="${RECON_DRIVER_BUILD_DIR:-build/driverkit}"
DERIVED_DIR="$BUILD_DIR/Derived"
MODULE_CACHE_DIR="$DERIVED_DIR/ModuleCache"
APP_DIR="$BUILD_DIR/ReconDriverApp.app"
DEXT_ID="com.openrecon.recon-driver.dext"
DEXT_DIR="$APP_DIR/Contents/Library/SystemExtensions/$DEXT_ID"
DEXT_CONTENTS="$DEXT_DIR/Contents"

rm -rf "$BUILD_DIR"
mkdir -p "$DERIVED_DIR" "$MODULE_CACHE_DIR" "$DEXT_CONTENTS/MacOS" "$APP_DIR/Contents/MacOS"

xcrun iig \
  --def DriverKit/ReconDriver/ReconDriver.iig \
  --header "$DERIVED_DIR/ReconDriver.h" \
  --impl "$DERIVED_DIR/ReconDriver.iig.cpp" \
  --framework-name DriverKit \
  --deployment-target "$DRIVERKIT_VERSION" \
  -- \
  -isysroot "$DRIVERKIT_SDK" \
  -target "unknown-apple-driverkit$DRIVERKIT_VERSION" \
  -x c++ \
  -D__IIG=1 \
  -I"$DERIVED_DIR"

mkdir -p "$DERIVED_DIR/DriverKit"
cp "$DERIVED_DIR/ReconDriver.h" "$DERIVED_DIR/DriverKit/ReconDriver.h"

xcrun --sdk driverkit clang \
  -target "$ARCH-apple-driverkit$DRIVERKIT_VERSION" \
	  -isysroot "$DRIVERKIT_SDK" \
	  -Wall -Wextra -Werror \
	  ${RECON_DRIVER_CFLAGS:-} \
	  -ISources/ReconCore/include \
	  -c Sources/ReconCore/recon_buttons.c \
  -o "$DERIVED_DIR/recon_buttons.o"

xcrun --sdk driverkit clang \
  -target "$ARCH-apple-driverkit$DRIVERKIT_VERSION" \
	  -isysroot "$DRIVERKIT_SDK" \
	  -Wall -Wextra -Werror \
	  ${RECON_DRIVER_CFLAGS:-} \
	  -ISources/ReconCore/include \
	  -c Sources/ReconCore/recon_decoder.c \
  -o "$DERIVED_DIR/recon_decoder.o"

xcrun --sdk driverkit clang \
  -target "$ARCH-apple-driverkit$DRIVERKIT_VERSION" \
	  -isysroot "$DRIVERKIT_SDK" \
	  -Wall -Wextra -Werror \
	  ${RECON_DRIVER_CFLAGS:-} \
	  -ISources/ReconCore/include \
	  -c Sources/ReconCore/recon_hid_report.c \
  -o "$DERIVED_DIR/recon_hid_report.o"

xcrun --sdk driverkit clang \
  -target "$ARCH-apple-driverkit$DRIVERKIT_VERSION" \
	  -isysroot "$DRIVERKIT_SDK" \
	  -Wall -Wextra -Werror \
	  ${RECON_DRIVER_CFLAGS:-} \
	  -ISources/ReconCore/include \
	  -c Sources/ReconCore/recon_usb_descriptors.c \
  -o "$DERIVED_DIR/recon_usb_descriptors.o"

xcrun --sdk driverkit clang++ \
  -target "$ARCH-apple-driverkit$DRIVERKIT_VERSION" \
  -isysroot "$DRIVERKIT_SDK" \
  -fvisibility=hidden \
	  -fvisibility-inlines-hidden \
	  -Wall -Wextra -Werror \
	  ${RECON_DRIVER_CXXFLAGS:-} \
	  -I"$DERIVED_DIR" \
  -I"$DERIVED_DIR/DriverKit" \
  -IDriverKit/ReconDriver \
  -ISources/ReconCore/include \
  -iframework "$DRIVERKIT_SDK/System/DriverKit/System/Library/Frameworks" \
  -o "$DEXT_CONTENTS/MacOS/ReconDriver" \
  "$DERIVED_DIR/ReconDriver.iig.cpp" \
  DriverKit/ReconDriver/ReconDriver.cpp \
  "$DERIVED_DIR/recon_buttons.o" \
  "$DERIVED_DIR/recon_decoder.o" \
  "$DERIVED_DIR/recon_hid_report.o" \
  "$DERIVED_DIR/recon_usb_descriptors.o" \
  -framework DriverKit \
  -framework HIDDriverKit \
  -framework USBDriverKit

cp Resources/ReconDriverInfo.plist "$DEXT_CONTENTS/Info.plist"
cp Resources/ReconDriverAppInfo.plist "$APP_DIR/Contents/Info.plist"

swiftc \
  -target "$(uname -m)-apple-macos15.0" \
  -module-cache-path "$MODULE_CACHE_DIR" \
  -framework Foundation \
  -framework SystemExtensions \
  -o "$APP_DIR/Contents/MacOS/ReconDriverApp" \
  Sources/ReconDriverApp/main.swift

echo "$APP_DIR"
