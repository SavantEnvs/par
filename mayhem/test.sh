#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# Upstream's describe.h unit tests print one "✓ <spec>" / "✖ <spec>" line per spec and
# exit with the number of failed assertions. Each suite must report its known spec count.
B="$SRC/build/tests"
declare -A EXPECT=( [shapes]=16 [bubbles]=11 [sprune]=2 [strings]=9 [octasphere]=2 [filecache]=8 [filecache_lz4]=8 )
passed=0; failed=0
work=$(mktemp -d "${TMPDIR:-/tmp}/par-test.XXXXXX")
mkdir -p "$work/build"
for t in shapes bubbles sprune strings octasphere filecache filecache_lz4; do
  if [ ! -x "$B/test_$t" ]; then echo "missing $B/test_$t (build.sh bug)"; failed=$((failed+1)); continue; fi
  out=$(cd "$work" && "$B/test_$t" 2>&1); rc=$?
  ok=$(printf '%s\n' "$out" | grep -c '✓' || true)
  bad=$(printf '%s\n' "$out" | grep -c '✖' || true)
  want=${EXPECT[$t]}
  echo "test_$t: rc=$rc pass=$ok fail=$bad (expect $want)"
  passed=$((passed+ok)); failed=$((failed+bad))
  # A missing spec (crash/no-op) or a non-zero exit counts as a failure.
  if [ "$rc" -ne 0 ] || [ "$ok" -ne "$want" ]; then failed=$((failed+1)); printf '%s\n' "$out" | tail -20; fi
done
# Known-output check: the exported OBJ of the unit-test cube must hold 8 vertices / 12 faces.
if [ -f "$work/build/test_shapes_cube.obj" ] \
   && [ "$(grep -c '^v ' "$work/build/test_shapes_cube.obj")" -eq 8 ] \
   && [ "$(grep -c '^f ' "$work/build/test_shapes_cube.obj")" -eq 12 ]; then
  passed=$((passed+1)); echo "cube.obj: ok"
else
  failed=$((failed+1)); echo "cube.obj: wrong or missing"
fi
rm -rf "$work"
emit_ctrf "describe.h" "$passed" "$failed" 0
