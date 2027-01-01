#!/usr/bin/env bash
# Builds the single Cuterfish 1.0.0 release archive with the Debian 13
# pre-built packages inside (prebuilt/debian13).
#
# Usage: make-release-tarball.sh [REPO_DIR] [PREBUILT_DIR] [OUTPUT_TARBALL]
#   REPO_DIR        the published cuterfish tree (default .work/cuterfish-main)
#   PREBUILT_DIR    prebuilt/debian13 (default out/debian13/prebuilt/debian13)
#   OUTPUT_TARBALL  default cuterfish-1.0.0.tar.gz
set -Eeuo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
ROOT=$(cd "$HERE/../.." && pwd -P)
REPO=${1:-$ROOT/.work/cuterfish-main}
PREBUILT=${2:-$ROOT/out/debian13/prebuilt/debian13}
OUT=${3:-$ROOT/cuterfish-1.0.0.tar.gz}
[[ -d $REPO ]] || { echo "missing repo dir: $REPO" >&2; exit 1; }
[[ -f $PREBUILT/SHA256SUMS ]] || { echo "missing prebuilt dir: $PREBUILT" >&2; exit 1; }
mkdir -p "$(dirname "$OUT")"
tmp=$(mktemp -d "$(dirname "$OUT")/.cuterfish-release.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp -a "$REPO/." "$tmp/"
rm -rf "$tmp/.git"
mkdir -p "$tmp/packaging/debian13"
cp -a "$HERE/." "$tmp/packaging/debian13/"
rm -rf "$tmp/prebuilt/debian13"
mkdir -p "$tmp/prebuilt"
cp -a "$PREBUILT" "$tmp/prebuilt/debian13"
tar --owner=0 --group=0 --numeric-owner --sort=name -C "$tmp" -czf "$OUT.part" .
mv -f "$OUT.part" "$OUT"
echo "release archive: $OUT ($(du -h "$OUT" | cut -f1))"
sha256sum "$OUT"
