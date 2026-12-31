#!/bin/bash
# Breguet Pendule Sympathique + Harrison H4 Thermal + Optical RX Framing Test Suite
# Run: bash tests/test_sympathique.sh

set -euo pipefail

REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO_DIR"

echo "============================================"
echo "Sympathique & Optical RX Framing Test Suite"
echo "============================================"

BIN="/tmp/sympathique_test"
gcc -Wall -Wextra -Werror -O2 -o "$BIN" tests/test_sympathique.c -lm
"$BIN"
status=$?

if [ $status -eq 0 ]; then
    echo "PASS: all Sympathique and Optical RX framing tests succeeded"
else
    echo "FAIL: $status assertion(s) failed"
fi
exit $status
