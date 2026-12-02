#!/usr/bin/env bash
# Compila e roda os testes do firmware no computador.
# Dentro do container:  firmware/test/host/run.sh
# Pelo Windows/Linux:   docker run --rm -v "<repo>/firmware:/src:ro" espressif/idf:v5.5.4 bash /src/test/host/run.sh
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
BUILD="${BUILD_DIR:-/tmp/firmware-host-tests}"

cmake -S "$HERE" -B "$BUILD" -DCMAKE_BUILD_TYPE=Debug > /dev/null
cmake --build "$BUILD" -- --no-print-directory > /dev/null
status=0
for t in test_schedule test_command test_feed_report test_telemetry test_sensors test_dispense; do
    echo "== $t"
    "$BUILD/$t" || status=1
done
exit $status
