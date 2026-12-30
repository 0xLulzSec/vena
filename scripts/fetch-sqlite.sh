#!/bin/sh
# Fetch the vendored SQLite amalgamation (public domain) used by vena-sqlite.
# The 8.9 MB sqlite3.c is not committed; this script downloads the official
# amalgamation and verifies it against the pinned checksum.
set -eu
cd "$(dirname "$0")/.."
DEST="vena-sqlite/vendor"
EXPECTED="e3f5d6901e7492af4a1fc8c4d745cae84c264942524c3fbfc02b82a5ca8818c8"
if [ -f "$DEST/sqlite3.c" ] && echo "$EXPECTED  $DEST/sqlite3.c" | sha256sum -c - >/dev/null 2>&1; then
  echo "sqlite3.c already present and verified."
  exit 0
fi
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
URL="https://sqlite.org/2025/sqlite-amalgamation-3500400.zip"
echo "Downloading $URL"
curl -fsSL "$URL" -o "$TMP/sqlite.zip"
cd "$TMP" && unzip -q sqlite.zip && cd - >/dev/null
cp "$TMP"/sqlite-amalgamation-3500400/sqlite3.c "$DEST/sqlite3.c"
cp "$TMP"/sqlite-amalgamation-3500400/sqlite3.h "$DEST/sqlite3.h"
echo "$EXPECTED  $DEST/sqlite3.c" | sha256sum -c -
echo "SQLite amalgamation installed in $DEST (public domain)."
