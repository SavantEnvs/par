#!/usr/bin/env bash
#
# mayhem/build.sh — build this repo's fuzz harness(es). EDIT per repo.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# par is a set of header-only libraries: each harness compiles one header with its
# PAR_<NAME>_IMPLEMENTATION, so the project code is instrumented in the same TU.
OUT="$SRC/build"            # gitignored by upstream (.gitignore: build)
mkdir -p "$OUT/tests"

"$CC" $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.c" -o "$OUT/lsan_off.o"
"$CC" $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

# 1+2) Fuzz harnesses (libFuzzer) and their standalone reproducers.
# -fsanitize=fuzzer-no-link puts SanCov edge instrumentation on the harness TU, which holds the
# whole library implementation. Without it libFuzzer and Mayhem see no coverage at all.
# A few UBSan checks are relaxed on single TUs (only when sanitizers are on; ASan and the
# rest of UBSan stay on and halting), because upstream trips them on almost every valid input:
#   sprune:        pointer-overflow + nonnull-attribute. When an axis sweep finds no overlaps,
#                  par_qsort(NULL, 0, ...) computes NULL + 0 (par_sprune.h:189) and
#                  bsearch()/qsort get a NULL array of 0 elements (par_sprune.h:438).
#   lsystem/shapes: nonnull-attribute. par_shapes_clone memcpy()s 0 bytes from the NULL buffers
#                  of an empty mesh (par_shapes.h:1588), which create_lsystem does on every program.
#   shapes:        also pointer-overflow. par_shapes_merge of two empty meshes reallocs the
#                  triangle buffer to 0 elements (NULL) and computes NULL + 0 (par_shapes.h:714).
extra_flags() {
  [ -n "$SANITIZER_FLAGS" ] || return 0
  case "$1" in
    sprune) echo "-fno-sanitize=pointer-overflow,nonnull-attribute" ;;
    lsystem) echo "-fno-sanitize=nonnull-attribute" ;;
    shapes) echo "-fno-sanitize=pointer-overflow,nonnull-attribute" ;;
  esac
}
for t in lsystem shapes string_blocks msquares bubbles streamlines sprune; do
  "$CC" $SANITIZER_FLAGS $(extra_flags "$t") -fsanitize=fuzzer-no-link $DEBUG_FLAGS -std=gnu99 \
      -I"$SRC" -I"$SRC/mayhem/harnesses" \
      -c "$SRC/mayhem/harnesses/fuzz_$t.c" -o "$OUT/fuzz_$t.o"
  # The standalone reproducer gets its own object without SanCov, so it links with no
  # libFuzzer runtime even when SANITIZER_FLAGS is empty.
  "$CC" $SANITIZER_FLAGS $(extra_flags "$t") $DEBUG_FLAGS -std=gnu99 \
      -I"$SRC" -I"$SRC/mayhem/harnesses" \
      -c "$SRC/mayhem/harnesses/fuzz_$t.c" -o "$OUT/fuzz_$t-standalone.o"
  "$CC" $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE \
      "$OUT/fuzz_$t.o" "$OUT/lsan_off.o" -lm -o "$OUT/fuzz_$t"
  "$CC" $SANITIZER_FLAGS $DEBUG_FLAGS \
      "$OUT/fuzz_$t-standalone.o" "$OUT/standalone_main.o" "$OUT/lsan_off.o" -lm -o "$OUT/fuzz_$t-standalone"
done

# 3) Upstream's unit tests (the suites .travis.yml runs: test/CMakeLists.txt targets; none of
#    them needs network/curl), with normal flags, so mayhem/test.sh only runs them.
#    test_filecache_lz4.c #includes the vendored test/lz4.c.
T="$SRC/test"
for t in shapes bubbles sprune filecache filecache_lz4; do
  "$CC" -O1 -std=c11 $COVERAGE_FLAGS -I"$SRC" -I"$T" "$T/test_$t.c" "$T/console-colors.c" \
      -lm -o "$OUT/tests/test_$t"
done
"$CC" -O1 -c $COVERAGE_FLAGS -I"$T" "$T/console-colors.c" -o "$OUT/tests/console-colors.o"
for t in strings octasphere; do
  "$CXX" -O1 -std=c++17 $COVERAGE_FLAGS -I"$SRC" -I"$T" "$T/test_$t.cpp" \
      "$OUT/tests/console-colors.o" -lm -o "$OUT/tests/test_$t"
done
