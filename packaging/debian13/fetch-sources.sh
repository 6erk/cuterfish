#!/usr/bin/env bash
# Fetch the Cutefish 1.0 sources for the Debian 13 packages.
# Usage: fetch-sources.sh [SRC_DIR] [OVERLAY_DIR]
# Repositories are pinned to the revisions the Cuterfish overlay was made
# against, so a rebuild produces the same packages.
set -Eeuo pipefail
SRC=${1:-$HOME/cf/src}
OVERLAY=${2:-$HOME/cf/overlay}
REPO_BASE=${CUTERFISH_REPO_BASE:-https://github.com/cutefishos}

# repo:commit (empty commit = current main)
REPOS=(
  "cutefish-toolkit:ffbc7e715deead0f1a66db5b2bd6ab83b00586b5"
  "cutefish-framework:9c61873bfd63350b4d37955f367f7a102866e289"
  "cutefish-core:edf144f340b457d6d0b3462ffe6ea5f340cb0a24"
  "settings:2b1163e93278c86ee4ae0370ab0e06dfc084d42d"
  "filemanager:1e7ae30256493f5b398dc06b18c49336b6e6d0b1"
  "cutefish-compositor:0419151a95a74862426aee39447b4496b19d5dc4"
  "terminal:3189cbdf59fad4bf817f5c3a05ab629c71f3c6b0"
  "qt-plugins:cd204c6691456d5badbf57ffe03d4f03e7f368cd"
  "icons:e8cd78d458b1405aa50afa1074c360eed7d7faf5"
  "wallpapers:d0e37fb7e9a6498b0d5f31c51a7df3facbae15c9"
  "xdg-desktop-portal-cutefish:00b5828a55b5f103cfbe84dc91ee7011c965b1bb"
  "system-monitor:30991b89ad2345632716cc5d8ff7b3cb9a1e3ad1"
  "text-editor:8761b5b90c4117fc5eb5248e9ebe0ba5b34fa4eb"
  "video-player:6d8b46a1bec13b392584b0db9b8c60d63993ed67"
  "calendar:8a61133b670160ec7247908455305533ff6d268a"
  "calculator:6d8bec4374de6ef94e70b2c11f0b54cc8e8560e4"
  "clock:1c19161b022875a6d1029b365e934e8fd3245286"
  "disk-utility:130a2a8ef0c216615308adfc87f0f5a53c25986a"
  "preview:80fbd6871b882c386d174c3f24b6f2b5a5e70b5b"
)
mkdir -p "$SRC"
fetch_one() {
  local repo=$1 commit=$2 dir="$SRC/$1"
  if [[ -f $dir/CMakeLists.txt ]]; then return 0; fi
  mkdir -p "$dir"
  git -C "$dir" init -q
  git -C "$dir" remote add origin "$REPO_BASE/$repo.git"
  if [[ -n $commit ]]; then
    git -C "$dir" fetch -q --depth 1 origin "$commit"
    git -C "$dir" checkout -q FETCH_HEAD
  else
    git -C "$dir" fetch -q --depth 1 origin main
    git -C "$dir" checkout -q FETCH_HEAD
  fi
  echo "fetched $repo"
}
pids=()
for entry in "${REPOS[@]}"; do
  repo=${entry%%:*}; commit=${entry#*:}
  fetch_one "$repo" "$commit" > "$SRC/.fetch-$repo.log" 2>&1 &
  pids+=("$!")
  if (( ${#pids[@]} >= 4 )); then wait "${pids[0]}" || true; pids=("${pids[@]:1}"); fi
done
for pid in "${pids[@]}"; do wait "$pid" || true; done
for entry in "${REPOS[@]}"; do
  repo=${entry%%:*}
  [[ -f $SRC/$repo/CMakeLists.txt ]] || { echo "missing source: $repo" >&2; cat "$SRC/.fetch-$repo.log" >&2; exit 1; }
done

# Apply the Cuterfish overlay to the repositories it touches.
apply_overlay() {
  local name=$1 dest=$2
  [[ -d $OVERLAY/$name ]] || return 0
  cp -a "$OVERLAY/$name/." "$dest/"
  echo "overlay -> $dest"
}
apply_overlay cutefish-toolkit "$SRC/cutefish-toolkit"
apply_overlay cutefish-settings "$SRC/settings"
apply_overlay cutefish-compositor "$SRC/cutefish-compositor"
apply_overlay cutefish-core "$SRC/cutefish-core"
apply_overlay filemanager "$SRC/filemanager"

# Pinned Skia and PDFium sources used by the toolkit and the framework.
( cd "$SRC/cutefish-toolkit" && bash scripts/fetch-skia.sh ) &
p1=$!
( cd "$SRC/cutefish-framework" && bash scripts/fetch-pdfium.sh ) &
p2=$!
wait "$p1"
wait "$p2"
echo "sources ready in $SRC"
