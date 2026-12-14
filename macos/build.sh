#!/usr/bin/env bash
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"

ZSTD_PREFIX=""
if command -v brew >/dev/null 2>&1 && brew --prefix zstd >/dev/null 2>&1; then
  ZSTD_PREFIX="$(brew --prefix zstd)"
elif [ -d "/opt/homebrew/opt/zstd" ]; then
  ZSTD_PREFIX="/opt/homebrew/opt/zstd"
elif [ -d "/usr/local/opt/zstd" ]; then
  ZSTD_PREFIX="/usr/local/opt/zstd"
fi

if [ -z "$ZSTD_PREFIX" ] || [ ! -f "$ZSTD_PREFIX/include/zstd.h" ]; then
  echo "[ERROR] zstd not found. Install via: brew install zstd" >&2
  exit 1
fi

if [ -f "$ZSTD_PREFIX/lib/libzstd.a" ]; then
  ZSTD_LINK=("$ZSTD_PREFIX/lib/libzstd.a")
else
  ZSTD_LINK=("-L$ZSTD_PREFIX/lib" "-lzstd")
fi

clang++ -O3 -std=c++20 -Wall -Wextra -Wno-deprecated-declarations \
  -I"$ZSTD_PREFIX/include" \
  "$DIR/wx_core.cpp" "${ZSTD_LINK[@]}" -lsqlite3 -pthread \
  -o "$DIR/wx_core"

echo "[OK] Built $DIR/wx_core"
