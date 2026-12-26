#!/bin/sh
# Regression tests for ncut. Usage: tests/run.sh [path to ncut]

ncut=${1:-./ncut}
dir=$(mktemp -d) || exit 1
trap 'rm -rf "$dir"' EXIT
fail=0

# macOS has no timeout command
command -v timeout > /dev/null ||
  timeout () { perl -e 'alarm shift; exec @ARGV or exit 127' "$@"; }

# check NAME EXPECTED COMMAND...   (EXPECTED is a printf format)
check () {
  name=$1
  printf "$2" > "$dir/want"
  shift 2
  timeout 10 "$@" > "$dir/got" 2> /dev/null < "$dir/stdin"
  if cmp -s "$dir/want" "$dir/got"; then
    echo "ok   $name"
  else
    echo "FAIL $name"
    fail=1
  fi
}

# fails NAME COMMAND...   (expects exit status 1)
fails () {
  name=$1
  shift
  timeout 10 "$@" > /dev/null 2>&1 < /dev/null
  if [ $? -eq 1 ]; then
    echo "ok   $name"
  else
    echo "FAIL $name"
    fail=1
  fi
}

: > "$dir/stdin"
seq 10 > "$dir/ten"
echo 'one two three' > "$dir/a"
echo 'four five six' > "$dir/b"
printf 'a:b:c\nplain\n' > "$dir/colon"
printf 'abc\nxyz' > "$dir/nonl"
awk 'BEGIN { for (i = 0; i < 2047; i++) printf "a" }' > "$dir/edge"

check "fields" 'one three\n' "$ncut" -f1,3 "$dir/a"
check "columns" 'one w\n' "$ncut" -c1-3 -c6 "$dir/a"
check "output separator" 'one,two\n' "$ncut" -s, -f1-2 "$dir/a"
check "input separator" 'b c\n\n' "$ncut" -t: -f2- "$dir/colon"
check "keep separator" 'a:b\nplaina\n' "$ncut" -t: -T -s -f1 -c3 "$dir/colon"
check "pass through" 'b\nplain\n' "$ncut" -p -t: -f2 "$dir/colon"
check "increment" '1\n4\n7\n10\n' "$ncut" -l1- -i3 "$dir/ten"
check "no requests" 'one two three\n' "$ncut" "$dir/a"

version=$(sed -n 's/^#define VERSION "\(.*\)"$/\1/p' "$(dirname "$0")/../ncut.c")
check "version, short" "ncut $version\n" "$ncut" -V
check "version, long" "ncut $version\n" "$ncut" --version

echo 'dash file' > "$dir/-f1"
check "end of options" 'dash file\n' sh -c 'cd "$2" && "$1" -- -f1' sh \
  "$(realpath "$ncut")" "$dir"
check "combined flags" 'b:\nplain\n' "$ncut" -pTt: -f2 "$dir/colon"
check "separate arguments" '2\n5\n8\n' "$ncut" -l 2-9 -i 3 "$dir/ten"
check "empty output separator" 'onetwo\n' "$ncut" -s -f1,2 "$dir/a"
printf 'a b\tc d\n' > "$dir/tab"
check "default input separator" 'c d\n' "$ncut" -t -f2 "$dir/tab"
check "options after files" 'one\nfour\n' "$ncut" "$dir/a" -f1 "$dir/b"
check "option order" 'one,two three\n' "$ncut" -s, -f1 -s' ' -f2 -f3 "$dir/a"
check "standard input as -" 'one\nx\nfour\n' sh -c \
  'echo x y | "$1" -f1 "$2" - "$3"' sh "$ncut" "$dir/a" "$dir/b"

check "columns, many files" 'on\nfo\non\nfo\n' \
  "$ncut" -c1-2 "$dir/a" "$dir/b" "$dir/a" "$dir/b"
check "no final newline, line" 'abc\nxyz\n' "$ncut" -l1-2 "$dir/nonl"
check "no final newline, column" 'abc\nxyz\n' "$ncut" -c1-5 "$dir/nonl"
check "no final newline, field" 'abc\nxyz\n' "$ncut" -f1 "$dir/nonl"
check "no final newline, -t" 'abc\nxyz\n' "$ncut" -t -f1 "$dir/nonl"
check "no final newline, -p" 'abc\nxyz\n' "$ncut" -p -t -f1 "$dir/nonl"
check "no final newline, full buffer" 'a\n' "$ncut" -c1 "$dir/edge"
check "small -b" 'abc\nxyz\n' "$ncut" -b1 -c1-3 "$dir/nonl"

check "group past end of file" '1\n' "$ncut" -l100 -l1 "$dir/ten"
check "list past end of file" '1\n' "$ncut" -l100,101,1 "$dir/ten"
check "open range, then line" '9\n10\n1\n' "$ncut" -l9-,1 "$dir/ten"
check "piped input reread" '2\n1\n' sh -c 'seq 10 | "$1" -l2 -l1' sh "$ncut"

set --
while [ $# -lt 300 ]; do set -- "$@" "$dir/a"; done
[ "$("$ncut" -f1 "$@" | wc -l)" -eq 300 ] && echo "ok   300 files" ||
  { echo "FAIL 300 files"; fail=1; }

fails "missing list" "$ncut" -l
fails "empty list" "$ncut" -c ''
fails "bad list" "$ncut" -l1-x "$dir/ten"
fails "zero" "$ncut" -c0 "$dir/ten"
fails "missing file" "$ncut" "$dir/nonexistent"
fails "directory" "$ncut" -c1 "$dir"
fails "unknown option" "$ncut" -z "$dir/ten"
fails "unknown long option" "$ncut" --bogus "$dir/ten"
fails "missing increment" "$ncut" -l1- -i

exit $fail
