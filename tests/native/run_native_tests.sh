#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${TMPDIR:-/tmp}/quota_ui_state_test"
g++ -std=c++17 -Wall -Wextra -I"$ROOT/app/src/main/cpp" \
  "$ROOT/tests/native/ui_state_json_test.cpp" \
  "$ROOT/app/src/main/cpp/ui_state/ui_state_json.cpp" \
  "$ROOT/app/src/main/cpp/ui_state/fake_ui_state.cpp" \
  -pthread -o "$OUT"
"$OUT"
