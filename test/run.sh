#!/bin/bash
# Runs the native tests on a PC, without a controller. They take about half a minute.
#
#   test/run.sh [checkout]
#
# Needs bash and g++ (Linux, or WSL on Windows). The checkout has to be one where
# "pio run -e schism" has run, because the generated Protobuf code and the libraries are taken from
# its .pio folder. The default is the checkout that this script is in.
#
# FIRMWARE=path tests the sources of another checkout. TESTS="cobs link" runs only those.

set -e -o pipefail
TEST_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
FIRMWARE="$(cd "${FIRMWARE:-$TEST_DIR/..}" && pwd)"
PIO="$(cd "${1:-$FIRMWARE}" && pwd)/.pio"
TESTS="${TESTS:-cobs remap modes profiles link persistence schism}"

LIBS="$PIO/libdeps/schism"
GENERATED="$PIO/build/schism/nanopb/generated-src"
DRIVE="$PIO/build/schism/remapper_drive"
if [ ! -f "$GENERATED/config.pb.c" ]; then
    echo "No $GENERATED/config.pb.c. Run \"pio run -e schism\" there first." >&2
    exit 1
fi

OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

INCLUDES="-I$TEST_DIR/stubs -I$TEST_DIR -I$TEST_DIR/support -I$FIRMWARE/HAL/pico/include
    -I$FIRMWARE/lib/TUCompositeHID/include
    -I$FIRMWARE/include -I$LIBS/Nanopb -I$LIBS/PacketIO/src -I$LIBS/CRC32/src -I$GENERATED -I$DRIVE"
# Enums have to be as short as on the controller, because they are stored in Protobuf structs.
# That also lets any 8-bit value from the host sit in one until it has been checked. The compilers
# used here define that (no -fstrict-enums), so the sanitizer does not have to report it.
FLAGS="-O1 -g -fshort-enums -fsanitize=address,undefined -fno-sanitize-recover=undefined
    -fno-sanitize=enum"
# Unlike the Arduino toolchain, stop on anything that the compiler can prove to be wrong.
CXX_FLAGS="$FLAGS -std=gnu++17 -Wall -Werror=return-type -Werror=format
    -DFIXTURES=\"$TEST_DIR/fixtures\" -DREMAPPER_PAGE=\"$FIRMWARE/remapper/index.html\" -Wno-missing-field-initializers -Wno-unused-function -Wno-sign-compare"

SOURCES="
    $(ls "$FIRMWARE"/src/core/*.cpp "$FIRMWARE"/src/modes/*.cpp "$FIRMWARE"/src/util/*.cpp)
    $FIRMWARE/src/comms/B0XXInputViewer.cpp
    $FIRMWARE/src/input/GpioButtonInput.cpp
    $(ls "$FIRMWARE"/HAL/pico/src/core/*.cpp "$FIRMWARE"/HAL/pico/src/link/*.cpp)
    $(ls "$FIRMWARE"/HAL/pico/src/util/*.cpp "$FIRMWARE"/HAL/pico/src/*.cpp | grep -v /reboot.cpp)
    $FIRMWARE/HAL/pico/src/comms/ConfiguratorBackend.cpp
    $FIRMWARE/HAL/pico/src/comms/SerialLinkBackend.cpp
    $FIRMWARE/HAL/pico/src/comms/RemapperDrive.cpp
    $FIRMWARE/HAL/pico/src/comms/backend_init.cpp
    $FIRMWARE/HAL/pico/src/input/Pca9671Input.cpp
    $LIBS/CRC32/src/CRC32.cpp
    $LIBS/Nanopb/pb_common.c $LIBS/Nanopb/pb_encode.c $LIBS/Nanopb/pb_decode.c
    $GENERATED/config.pb.c
    $TEST_DIR/support/globals.cpp $TEST_DIR/support/main.cpp
    $(for test in $TESTS; do echo "$TEST_DIR/test_$test.cpp"; done)"

compile() {
    local object="$OUT/$(basename "$1").o"
    case "$1" in
        *.c) gcc $FLAGS $INCLUDES -c "$1" -o "$object" ;;
        *) g++ $CXX_FLAGS $INCLUDES -c "$1" -o "$object" ;;
    esac
}
export -f compile
export OUT FLAGS CXX_FLAGS INCLUDES
FLAGS="$(echo $FLAGS)" INCLUDES="$(echo $INCLUDES)" CXX_FLAGS="$(echo $CXX_FLAGS)"
echo $SOURCES | tr ' ' '\n' | xargs -P "$(nproc)" -I{} bash -c 'compile "{}"'

# A library, so that each test links only what it uses, and can replace the globals.
(cd "$OUT" && ar rcs firmware.a $(ls *.o | grep -v '^test_'))

run() {
    g++ $FLAGS "$OUT/test_$1.cpp.o" "$OUT/main.cpp.o" "$OUT/firmware.a" -o "$OUT/$1" &&
        "$OUT/$1" > "$OUT/$1.log" 2>&1
}
for test in $TESTS; do
    run "$test" &
    pids="$pids $!"
done
failed=""
for test in $TESTS; do
    set -- $pids
    wait "$1" || failed="$failed $test"
    shift
    pids="$*"
    echo "== $test"
    cat "$OUT/$test.log" 2> /dev/null || true
done

if [ -n "$failed" ]; then
    echo "FAILED:$failed"
    exit 1
fi
echo "All tests passed"
