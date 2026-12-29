#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# AMB-1 host tests: the maths, the platform pieces kept from Felucca / X0X, the instrument, and the
# whole firmware app in the simulator (tests/scenarios/*.amb: UI, chords, rhythm, persistence), with
# screenshots and audio in build/scenarios/.
#   tests/run_tests.sh
set -u
cd "$(dirname "$0")/.."
CC="${CC:-cc} -D_GNU_SOURCE"          # (Linux hides clock_gettime and friends under -std=c99)
FAIL=0
OUT=build/host
mkdir -p "$OUT" build/scenarios
run() {
    name="$1"; shift
    if "$@" > "$OUT/$name.log" 2>&1; then
        echo "  ok   $name"
    else
        echo "  FAIL $name (see $OUT/$name.log)"
        tail -15 "$OUT/$name.log" | sed 's/^/       /'
        FAIL=1
    fi
}
run fastmath sh -c "$CC -O2 -ffp-contract=off -Wall -Wextra -Werror -o $OUT/fastmath_test tests/host/fastmath_test.c -lm && $OUT/fastmath_test"
run master sh -c "$CC -O2 -Wall -Wextra -Werror -Ifirmware/src/app -o $OUT/master_test tests/host/master_test.c && $OUT/master_test && $CC -O2 -Wall -Wextra -Werror -DAISLING_QUIET_TEST=1 -Ifirmware/src/app -o $OUT/master_quiet_test tests/host/master_test.c && $OUT/master_quiet_test"
run encoder sh -c "$CC -O2 -w -Ifirmware/hal -o $OUT/encoder_test tests/host/encoder_test.c && $OUT/encoder_test"
run uac sh -c "$CC -O2 -w -Ifirmware/src -Ifirmware/hal -o $OUT/uac_test tests/host/uac_test.c -lm && $OUT/uac_test"
run trs sh -c "$CC -O2 -w -Ifirmware/src -Ifirmware/hal -o $OUT/trs_test tests/host/trs_test.c && $OUT/trs_test"
run uart-dma sh -c "$CC -O2 -w -Ifirmware/src -Ifirmware/hal -o $OUT/uart_dma_test tests/host/uart_dma_test.c && $OUT/uart_dma_test"
# the same test against the old poll must fail, or it proves nothing
run uart-dma-control sh -c "$CC -O2 -w -DLEGACY_CONTROL -Ifirmware/src -Ifirmware/hal -o $OUT/uart_dma_legacy tests/host/uart_dma_test.c && ! $OUT/uart_dma_legacy"
run usb-desc sh -c "$CC -O2 -w -DT_CDC=0 -Ifirmware/src -Ifirmware/hal -o $OUT/usb_desc_test tests/host/usb_desc_test.c -lm && $OUT/usb_desc_test"
run usb-desc-cdc sh -c "$CC -O2 -w -DT_CDC=1 -Ifirmware/src -Ifirmware/hal -o $OUT/usb_desc_cdc tests/host/usb_desc_test.c -lm && $OUT/usb_desc_cdc"
run usb-desc-fx sh -c "$CC -O2 -w -DT_CDC=0 -DT_SPK=1 -Ifirmware/src -Ifirmware/hal -o $OUT/usb_desc_fx tests/host/usb_desc_test.c -lm && $OUT/usb_desc_fx"
run spk sh -c "$CC -O2 -w -Ifirmware/src -Ifirmware/hal -o $OUT/spk_test tests/host/spk_test.c -lm && $OUT/spk_test"
# the port as a host: usb.c built over a pretend SIE (the registers an array, sie_rd / sie_wr the test's)
run usb-host sh -c "mkdir -p $OUT/uh/src $OUT/uh/hal && cp firmware/src/usb_host.c firmware/src/usb_host_desc.h $OUT/uh/src && \
    sed -e 's/^static void sie_wr(/static void hw_sie_wr(/' -e 's/^static uint32_t sie_rd(/static uint32_t hw_sie_rd(/' \
        firmware/src/usb.c >$OUT/uh/src/usb.c && cp firmware/hal/fm1_cc.h $OUT/uh/hal && \
    sed -e 's/(volatile uint32_t \*)/(volatile uint32_t *)fake_reg(/' -e 's/^\(#define.*fake_reg([^/]*)\)/\1)/' -e 's/__asm__ volatile([^;]*;//' \
        firmware/hal/fm1_usb.h >$OUT/uh/hal/fm1_usb.h && \
    $CC -O2 -w -I$OUT/uh/src -o $OUT/usb_host_test tests/host/usb_host_test.c -lm && $OUT/usb_host_test"
run amb sh -c "$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DEN_HOST -Ifirmware/src/dsp \
    -o $OUT/amb_test tests/host/amb_test.c firmware/src/dsp/amb.c -lm && $OUT/amb_test"
run usbtap sh -c "$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DEN_HOST -Ifirmware/src/dsp \
    -o $OUT/usbtap_test tests/host/usbtap_test.c firmware/src/dsp/amb.c -lm && $OUT/usbtap_test"
run golden sh -c "$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DEN_HOST -Ifirmware/src/dsp \
    -o $OUT/golden_test tests/host/golden_test.c firmware/src/dsp/amb.c -lm && $OUT/golden_test"
run seq sh -c "$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -Ifirmware/src/dsp -o $OUT/seq_test tests/host/seq_test.c firmware/src/dsp/seq.c && $OUT/seq_test"
run loader-screen sh -c "$CC -O2 -Wall -Wextra -Werror -o $OUT/ldr_ui_test tests/host/ldr_ui_test.c && $OUT/ldr_ui_test"
run storage sh -c "$CC -O2 -o $OUT/storage_test tests/storage_test.c && $OUT/storage_test"
run rescue python3 tests/rescue_test.py
# the update path, against the firmware package (Felucca's tests; needs ./build.sh)
if [ -f build/amb.fwsc ]; then
    run ota-entry sh -c "$CC -o $OUT/ota_test tests/ota_test.c && $OUT/ota_test build/amb.fwsc"
    if [ -z "${AC79_SDK:-}" ]; then
        echo "  skip update-loader (needs AC79_SDK, as the build)"
    else
    run update-loader sh -c "head -c 100000 build/amb.bin > $OUT/old_app.bin && \
        python3 tools/fm1pkg_make.py $OUT/old_app.bin build/loader/ota.bin $OUT/old.fwsc >/dev/null && \
        $CC -o $OUT/ldr_test tests/ldr_test.c && $OUT/ldr_test $OUT/old.fwsc build/amb.fwsc"
    fi
    run installer python3 tests/install_test.py
else
    echo "  skip update-path tests (no build/amb.fwsc: run ./build.sh)"
fi
run host-build sh host/build_host.sh
if command -v node >/dev/null 2>&1; then
    run visualiser node tests/host/vis_test.mjs web/visualiser/index.html
    run packfile sh -c "python3 tools/make_pack.py packs/saints-sinners.json >/dev/null && node tests/web/packfile_test.mjs"   # the page's pack reader against pk_check
fi
if command -v emcc >/dev/null 2>&1; then
    run emu sh -c "sh web/emu/build.sh >/dev/null && node tests/host/emu_test.mjs build/emu/amb.wasm"
    run app sh -c "sh web/app/build.sh >/dev/null && node tests/host/app_test.mjs build/app/amb.wasm"
fi
run pack python3 tools/make_pack.py packs/saints-sinners.json   # (scenario pack installs it)
mkdir -p build/scenarios/fx                      # AISLING FX-1's screen, in each state of the stream from the computer
for st in 0 1 2 3; do
    mkdir -p "build/scenarios/fx/$st"
    run "scenario-fx-$st" env AMB_FXSTATE=$st build/host/amb_host_fx tests/scenarios-fx/fx.amb "build/scenarios/fx/$st"
done
mkdir -p build/scenarios/fx/pedal                # .. a pedal's face
run "scenario-fx-pedal" build/host/amb_host_fx tests/scenarios-fx/pedal.amb build/scenarios/fx/pedal
run "scenario-fx-pedalsonly" build/host/amb_host_fx tests/scenarios-fx/pedalsonly.amb build/scenarios/fx/pedal
run "scenario-fx-pedalsave" build/host/amb_host_fx tests/scenarios-fx/pedalsave.amb build/scenarios/fx/pedal
run "scenario-fx-chain" build/host/amb_host_fx tests/scenarios-fx/chain.amb build/scenarios/fx/pedal
run "scenario-fx-presets" build/host/amb_host_fx tests/scenarios-fx/presets.amb build/scenarios/fx/pedal
run "scenario-fx-shelf" build/host/amb_host_fx tests/scenarios-fx/shelf.amb build/scenarios/fx/pedal
run "scenario-fx-oldsave" build/host/amb_host_fx tests/scenarios-fx/oldsave.amb build/scenarios/fx/pedal   # .. from before Snail
run "scenario-fx-snailkeys" sh -c "python3 tests/host/pluck_raw.py build/scenarios/fx/pluck.raw && AMB_FXCARD=0 AMB_FXRAW=build/scenarios/fx/pluck.raw build/host/amb_host_fx tests/scenarios-fx/snailkeys.amb build/scenarios/fx/pedal"
for st in 1 4; do                                # .. Input saved on Card: no card at the next start (1), and one (4)
    run "scenario-fx-cardsave-$st" env AMB_FXCARD=$st build/host/amb_host_fx "tests/scenarios-fx/cardsave$st.amb" build/scenarios/fx/pedal
done
run scenario-fx-quilt env AMB_FXSTATE=3 build/host/amb_host_fx tests/scenarios-fx/quilt.amb build/scenarios/fx/3   # the gnomes
for st in 0 1 2; do                              # .. never over a message
    run "scenario-fx-quilt-off-$st" env AMB_FXSTATE=$st build/host/amb_host_fx tests/scenarios-fx/quilt-off.amb "build/scenarios/fx/$st"
done
for st in 1 2 3 4; do                            # .. and with a USB sound card as the input
    mkdir -p "build/scenarios/fx/card$st"
    run "scenario-fx-card-$st" env AMB_FXCARD=$st build/host/amb_host_fx tests/scenarios-fx/card.amb "build/scenarios/fx/card$st"
done
# the scenarios, five at a time (each has its own folder); what each said is shown in order afterwards
ls tests/scenarios/*.amb | xargs -P 5 -I{} sh -c 'n=$(basename "$1" .amb); d=build/scenarios/$n; mkdir -p "$d"
    build/host/amb_host "$1" "$d" >"$d/said.txt" 2>&1; echo $? >"$d/exit.txt"' _ {}
for s in tests/scenarios/*.amb; do
    n=$(basename "$s" .amb)
    run "scenario-$n" sh -c 'cat "$1/said.txt"; exit "$(cat "$1/exit.txt")"' _ "build/scenarios/$n"
done
[ $FAIL -eq 0 ] && echo "all tests passed" || echo "TESTS FAILED"
exit $FAIL
