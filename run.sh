#!/bin/sh
set -eu
trap 'exit 0' INT
umask 077
root=$(pwd)
project=$(dirname "$(realpath "$0")")
export B7_FILTER="$(realpath -m "${B7_FILTER:-$project/config/severity.conf}")"
export B7_SOURCE_A="$(realpath -e "${1:-samples/a.log}")"
export B7_SOURCE_B="$(realpath -e "${2:-samples/b.log}")"
for file in "$B7_SOURCE_A" "$B7_SOURCE_B"; do
    test -f "$file" && test -r "$file" || exit 1
done
test -d logs && test ! -L logs || exit 1
run=$(mktemp -d logs/run.XXXXXXXX)
export B7_ARCHIVE="$run/archive.log"
cd "$run"
exec "$project/build/launcher" "$root/build"
