#!/bin/bash
# Moves Pocket Armada to Pocket Native's newest release, or the one named:
#
#   ./update.sh [v0.7.6]
#     W=<work folder>   default ./work
#
# upstream.txt and patches/ are written only if our changes go onto it. Where
# they don't, it says which files need a hand: put those right in the source
# tree it names and run ./update.sh --continue. Prints "updated" or "current".
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mkdir -p "${W:-$HERE/work}" && cd "${W:-$HERE/work}" && pwd)
URL=${UPSTREAM:-https://github.com/whovian64/pocket-native.git}
SRC=$W/update
read -r OLD COMMIT < <(grep -v '^#' "$HERE/upstream.txt")
# what build.sh puts in from here in place of theirs
OURS=(. ':!assets/logo' ':!assets/fonts/menu.font')

finish() {
  # the lock file is Cargo's to put right, for our one dependency more
  if git -C "$SRC" diff --name-only --diff-filter=U | grep -qx Cargo.lock; then
    git -C "$SRC" checkout -q "$1" -- Cargo.lock
    (cd "$SRC" && cargo metadata --format-version 1 >/dev/null)
    git -C "$SRC" add Cargo.lock
  fi
  local left; left=$(git -C "$SRC" diff --name-only --diff-filter=U)
  if [ -n "$left" ] || git -C "$SRC" grep -qE '^(<<<<<<<|>>>>>>>) ' -- '*.rs' '*.toml' '*.py' '*.md'; then
    echo "Pocket Native $1 changed what we change too, in:" >&2
    { echo "$left"; git -C "$SRC" grep -lE '^(<<<<<<<|>>>>>>>) ' -- '*.rs' '*.toml' '*.py' '*.md' || true; } | sed '/^$/d' | sort -u | sed 's/^/  /' >&2
    echo "Resolve them in $SRC, then run: ./update.sh --continue" >&2
    echo "$1" > "$W/update.tag"
    exit 1
  fi
  git -C "$SRC" add -A
  git -C "$SRC" diff --cached "$1" -- "${OURS[@]}" > "$HERE/patches/0001-armada.patch"
  { echo "# the Pocket Native release this is made from, and its commit: update.sh writes it"; echo "$1 $(git -C "$SRC" rev-parse "$1^{commit}")"; } > "$HERE/upstream.txt"
  rm -f "$W/update.tag"
  echo "updated $OLD to $1"
}

if [ "${1:-}" = --continue ]; then
  [ -f "$W/update.tag" ] || { echo "no update to go on with" >&2; exit 1; }
  git -C "$SRC" add -A
  finish "$(cat "$W/update.tag")"
  exit
fi
NEW=${1:-$(git ls-remote --tags --refs "$URL" 'v*' | sed 's|.*refs/tags/||' | grep -E '^v[0-9]+(\.[0-9]+)+$' | sort -V | tail -1)}
[ -n "$NEW" ] || { echo "no release found at $URL" >&2; exit 1; }
# never back by itself, only to one named
if [ "$NEW" = "$OLD" ] || { [ -z "${1:-}" ] && [ "$(printf '%s\n%s\n' "$OLD" "$NEW" | sort -V | tail -1)" = "$OLD" ]; }; then
  echo "current $OLD"
  exit
fi
[ ! -f "$W/update.tag" ] || { echo "an update to $(cat "$W/update.tag") is half done in $SRC: ./update.sh --continue, or delete $W/update.tag" >&2; exit 1; }
[ -d "$SRC/.git" ] || git clone -q --filter=blob:none "$URL" "$SRC"
git -C "$SRC" fetch -q --tags --force "$URL"
git -C "$SRC" reset -q --hard; git -C "$SRC" clean -qfd
# the files we change as they were, which a three-way merge starts from
git -C "$SRC" checkout -q "$COMMIT"
git -C "$SRC" checkout -q "$NEW"
git -C "$SRC" apply --3way "$HERE"/patches/*.patch 2> "$W/update.log" || true
grep -vE "^(Applied patch|Falling back|Checking patch|U )" "$W/update.log" | grep "^error" >&2 && { echo "the patch could not be read, see $W/update.log" >&2; exit 1; }
finish "$NEW"
