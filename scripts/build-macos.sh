#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="1.0.0"
MIN_MACOS="13.0"
ARCH_MODE="universal"
BUILD_MODE="release"
MAKE_DMG=0
RUN_TESTS=0
WERROR=0

usage() {
    cat <<'EOF'
Usage: ./scripts/build-macos.sh [options]

Options:
  --arch <universal|native|arm64|x86_64>  Target architecture (default: universal)
  --debug                                 Build with debug symbols (-O0 -g)
  --dmg                                   Also package a drag-to-Applications .dmg
  --test                                  Build and run C++17 calendar unit tests
  --werror                                Treat compiler warnings as errors
  -h, --help                              Show this help message

Environment:
  CODESIGN_IDENTITY                       Codesigning identity (default: "-" ad-hoc)
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --arch)
            [[ $# -ge 2 ]] || { echo "Missing value for --arch" >&2; exit 2; }
            ARCH_MODE="$2"
            shift 2
            ;;
        --debug)
            BUILD_MODE="debug"
            shift
            ;;
        --dmg)
            MAKE_DMG=1
            shift
            ;;
        --test)
            RUN_TESTS=1
            shift
            ;;
        --werror)
            WERROR=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

case "$ARCH_MODE" in
    universal) ARCHS=("arm64" "x86_64") ;;
    native)    ARCHS=("$(uname -m)") ;;
    arm64)     ARCHS=("arm64") ;;
    x86_64)    ARCHS=("x86_64") ;;
    *)
        echo "Invalid --arch: $ARCH_MODE" >&2
        exit 2
        ;;
esac

OUT_DIR="$ROOT_DIR/build/macos"
OBJ_DIR="$OUT_DIR/obj/$BUILD_MODE"
APP_BUNDLE="$OUT_DIR/Segah.app"

mkdir -p "$OUT_DIR"

COMMON_WARNINGS=(-Wall -Wextra)
if [[ "$WERROR" -eq 1 ]]; then
    COMMON_WARNINGS+=(-Werror)
fi

if [[ "$BUILD_MODE" == "debug" ]]; then
    OPT_FLAGS=(-O0 -g)
else
    OPT_FLAGS=(-O2)
fi

if [[ "$RUN_TESTS" -eq 1 ]]; then
    echo "==> Building and running calendar unit tests..."
    TEST_BIN="$OUT_DIR/calendar_tests"
    clang++ -std=c++17 "${OPT_FLAGS[@]}" "${COMMON_WARNINGS[@]}" -Werror \
        -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/calendar" \
        "$ROOT_DIR/src/calendar/jalali.cpp" \
        "$ROOT_DIR/src/calendar/native_calendar.cpp" \
        "$ROOT_DIR/src/calendar/calendar_service.cpp" \
        "$ROOT_DIR/tests/calendar_tests.cpp" \
        -o "$TEST_BIN"
    "$TEST_BIN"
fi

CPP_SOURCES=(
    "$ROOT_DIR/src/calendar/jalali.cpp"
    "$ROOT_DIR/src/calendar/native_calendar.cpp"
    "$ROOT_DIR/src/calendar/calendar_service.cpp"
)

OBJCPP_SOURCES=(
    "$ROOT_DIR/src/macos/calendar_platform_mac.mm"
    "$ROOT_DIR/src/macos/mac_theme.mm"
    "$ROOT_DIR/src/macos/card_panel.mm"
    "$ROOT_DIR/src/macos/popover_window.mm"
    "$ROOT_DIR/src/macos/about_window.mm"
    "$ROOT_DIR/src/macos/login_item.mm"
    "$ROOT_DIR/src/macos/status_bar_controller.mm"
    "$ROOT_DIR/src/macos/main.mm"
)

FRAMEWORKS=(
    -framework Cocoa
    -framework CoreText
    -framework QuartzCore
    -framework ServiceManagement
    -framework Foundation
)

SLICE_BINS=()
for arch in "${ARCHS[@]}"; do
    echo "==> Compiling Segah ($BUILD_MODE, $arch, macOS $MIN_MACOS+)..."
    ARCH_OBJ="$OBJ_DIR/$arch"
    mkdir -p "$ARCH_OBJ"
    OBJS=()

    for src in "${CPP_SOURCES[@]}"; do
        name="$(basename "$src" .cpp)"
        obj="$ARCH_OBJ/${name}.o"
        clang++ -std=c++17 -arch "$arch" "-mmacosx-version-min=$MIN_MACOS" \
            "${OPT_FLAGS[@]}" "${COMMON_WARNINGS[@]}" \
            -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/calendar" \
            -c "$src" -o "$obj"
        OBJS+=("$obj")
    done

    for src in "${OBJCPP_SOURCES[@]}"; do
        name="$(basename "$src" .mm)"
        obj="$ARCH_OBJ/${name}.o"
        clang++ -std=c++17 -ObjC++ -fobjc-arc -arch "$arch" "-mmacosx-version-min=$MIN_MACOS" \
            "${OPT_FLAGS[@]}" "${COMMON_WARNINGS[@]}" \
            -I"$ROOT_DIR/src" -I"$ROOT_DIR/src/calendar" -I"$ROOT_DIR/src/macos" \
            -c "$src" -o "$obj"
        OBJS+=("$obj")
    done

    slice_bin="$ARCH_OBJ/Segah"
    clang++ -arch "$arch" "-mmacosx-version-min=$MIN_MACOS" \
        "${OBJS[@]}" "${FRAMEWORKS[@]}" -o "$slice_bin"
    SLICE_BINS+=("$slice_bin")
done

echo "==> Assembling Segah.app bundle..."
rm -rf "$APP_BUNDLE"
mkdir -p "$APP_BUNDLE/Contents/MacOS" "$APP_BUNDLE/Contents/Resources"

if [[ "${#SLICE_BINS[@]}" -gt 1 ]]; then
    lipo -create "${SLICE_BINS[@]}" -output "$APP_BUNDLE/Contents/MacOS/Segah"
else
    cp "${SLICE_BINS[0]}" "$APP_BUNDLE/Contents/MacOS/Segah"
fi
chmod +x "$APP_BUNDLE/Contents/MacOS/Segah"

cp "$ROOT_DIR/resources/macos/Info.plist" "$APP_BUNDLE/Contents/Info.plist"
cp "$ROOT_DIR/resources/vazirmatn-ui-regular.ttf" "$APP_BUNDLE/Contents/Resources/vazirmatn-ui-regular.ttf"
cp "$ROOT_DIR/resources/segah.png" "$APP_BUNDLE/Contents/Resources/segah.png"

# Generate AppIcon.icns from resources/segah.png using built-in macOS tools.
# Normalize 4-bit indexed PNG to 8-bit RGBA first, try iconutil, and fall back
# to sips direct ICNS output when iconutil rejects the iconset.
ICONSET_DIR="$OUT_DIR/AppIcon.iconset"
RGBA_TIFF="$OUT_DIR/segah_rgba.tiff"
RGBA_PNG="$OUT_DIR/segah_rgba.png"
rm -rf "$ICONSET_DIR" "$RGBA_TIFF" "$RGBA_PNG"
mkdir -p "$ICONSET_DIR"
sips -s format tiff "$ROOT_DIR/resources/segah.png" --out "$RGBA_TIFF" >/dev/null
sips -s format png "$RGBA_TIFF" --out "$RGBA_PNG" >/dev/null
for sz in 16 32 128 256 512; do
    sips -s format png -z "$sz" "$sz" "$RGBA_PNG" --out "$ICONSET_DIR/icon_${sz}x${sz}.png" >/dev/null
    dbl=$((sz * 2))
    sips -s format png -z "$dbl" "$dbl" "$RGBA_PNG" --out "$ICONSET_DIR/icon_${sz}x${sz}@2x.png" >/dev/null
done
if ! iconutil -c icns "$ICONSET_DIR" -o "$APP_BUNDLE/Contents/Resources/AppIcon.icns" 2>/dev/null; then
    sips -s format icns -z 512 512 "$RGBA_PNG" --out "$APP_BUNDLE/Contents/Resources/AppIcon.icns" >/dev/null
fi
rm -rf "$ICONSET_DIR" "$RGBA_TIFF" "$RGBA_PNG"

SIGN_ID="${CODESIGN_IDENTITY:--}"
echo "==> Signing Segah.app (identity: $SIGN_ID)..."
codesign --force --deep --sign "$SIGN_ID" "$APP_BUNDLE"

echo "==> Built: $APP_BUNDLE"

if [[ "$MAKE_DMG" -eq 1 ]]; then
    DMG_PATH="$OUT_DIR/Segah-${VERSION}-macos-${ARCH_MODE}.dmg"
    STAGE_DIR="$OUT_DIR/dmg-staging"
    echo "==> Packaging $DMG_PATH..."
    rm -rf "$STAGE_DIR" "$DMG_PATH"
    mkdir -p "$STAGE_DIR"
    cp -R "$APP_BUNDLE" "$STAGE_DIR/Segah.app"
    ln -s /Applications "$STAGE_DIR/Applications"
    hdiutil create -volname "Segah" -srcfolder "$STAGE_DIR" -ov -format UDZO "$DMG_PATH" >/dev/null
    rm -rf "$STAGE_DIR"
    echo "==> Packaged: $DMG_PATH"
fi
