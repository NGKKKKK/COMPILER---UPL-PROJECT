#!/usr/bin/env bash
# Chạy từ thư mục gốc dự án bằng make test.
cd "$(dirname "$0")/.." || exit 2
BIN=build/upl
pass=0
fail=0

if [ ! -x "$BIN" ]; then
    echo "Không tìm thấy $BIN. Hãy chạy make." >&2
    exit 2
fi

strip_cr() { tr -d '\r'; }
ok()  { echo "PASS  $1"; pass=$((pass+1)); }
bad() { echo "FAIL  $1 ($2)"; fail=$((fail+1)); }

check_valid() {
    local dir=$1 mode=$2 f got want expected
    for f in "$dir"/*.upl; do
        if ! got=$("$BIN" "$mode" "$f"); then
            bad "$f" "mã thoát khác 0"
            continue
        fi
        expected="${f%.upl}.tokens"
        if [ -f "$expected" ]; then
            got=$(awk '/^[0-9]+:/ {print $2}' <<< "$got")
            want=$(strip_cr < "$expected")
            if [ "$got" != "$want" ]; then
                bad "$f" "dãy token khác mong đợi"
                continue
            fi
        fi
        ok "$f"
    done
}

check_errors() {
    local dir=$1 mode=$2 f want got code
    for f in "$dir"/*.upl; do
        want=$(sed -n '1s@^// EXPECT: \([0-9][0-9]*\).*@\1@p' "$f")
        got=$("$BIN" "$mode" "$f" 2>/dev/null)
        code=$?
        got=${got##*$'\n'}
        if [ -n "$want" ] && [ "$code" -eq 1 ] && [ "$got" = "Found $want error(s)." ]; then
            ok "$f ($want lỗi)"
        else
            bad "$f" "mong đợi mã thoát 1 và $want lỗi, nhận mã $code và '$got'"
        fi
    done
}

check_log() {
    python3 tests/phase2/check_log.py "$@"
}

check_semantic_valid() {
    local f=$1 source="${1##*/}" base
    base="$tmp/${source%.upl}"
    cp "$f" "$base.upl" || exit 2
    if ! "$BIN" "$base.upl" >"$tmp/compile.stdout"; then
        bad "$f" "không biên dịch được"
    elif ! check_log "$base.log" "$source" success "" "${f%.upl}.json"; then
        bad "$f" "bảng ký hiệu hoặc liên kết biến trong TAC khác mong đợi"
    else
        ok "$f"
    fi
}

compile_and_run() {
    local f=$1 want="${1%.upl}.out" expected=()
    if [ -f "${1%.upl}.json" ]; then expected=("${1%.upl}.json"); fi
    local source="${1##*/}" dir="$tmp/thư mục JVM" base
    base="$dir/${source%.upl}"
    mkdir -p "$dir" && cp "$f" "$dir/$source" || exit 2

    if ! "$BIN" "$dir/$source" >"$tmp/compile.stdout"; then
        bad "$f" "không biên dịch được"
    elif [ ! -f "$base.tac" ] || [ ! -s "$base.j" ] || [ ! -s "$base.class" ]; then
        bad "$f" "thiếu TAC, Jasmin hoặc class"
    elif ! timeout 10s java -Xverify:all -cp "$dir" "${source%.upl}" >"$tmp/stdout"; then
        bad "$f" "lớp JVM lỗi hoặc chạy quá 10 giây"
    elif ! diff -u "$want" "$tmp/stdout"; then
        bad "$f" "kết quả JVM khác mong đợi"
    elif ! check_log "$base.log" "$source" success "" "${expected[@]}"; then
        bad "$f" "log JSON khác mong đợi"
    else
        ok "$f"
    fi
}

check_display() {
    local flag=$1 source=test05_log_jvm.upl
    local dir="$tmp/xem đầu ra $flag" base
    base="$dir/${source%.upl}"
    mkdir -p "$dir" && cp "tests/phase2/jvm/$source" "$dir/$source" || exit 2
    if ! "$BIN" "$flag" "$dir/$source" >"$dir/preview"; then
        bad "$flag" "không hiển thị được đầu ra"
        return
    fi
    if [ "$flag" = --tac ]; then
        cp "$base.tac" "$dir/expected"
    elif command -v javap >/dev/null; then
        javap -c "$base.class" >"$dir/expected"
    else
        python3 - "$base.class" >"$dir/expected" <<'PY'
import sys
from pathlib import Path

bytecode = Path(sys.argv[1]).read_bytes()
for offset in range(0, len(bytecode), 16):
    print(f"{offset:08x}: {bytecode[offset:offset + 16].hex(' ')}")
PY
    fi
    if [ -s "$base.tac" ] && [ -s "$base.j" ] && [ -s "$base.class" ] &&
       check_log "$base.log" "$source" success "" "tests/phase2/jvm/${source%.upl}.json" &&
       diff -u "$dir/expected" "$dir/preview"; then
        ok "$flag (hiển thị và giữ đủ đầu ra)"
    else
        bad "$flag" "nội dung hiển thị hoặc tệp đầu ra khác mong đợi"
    fi
}

compile_with_errors() {
    local f=$1 category=$2 expected=$3 code
    local source="${1##*/}" base
    base="$tmp/${source%.upl}"
    cp "$f" "$tmp/$source" || exit 2
    "$BIN" "$tmp/$source" >"$tmp/stdout" 2>"$tmp/stderr"
    code=$?
    if [ "$code" -ne 1 ] || [ -e "$base.tac" ] || [ -e "$base.j" ] || [ -e "$base.class" ]; then
        bad "$f" "cần mã thoát 1 và chỉ sinh log"
    elif ! check_log "$base.log" "$source" failed "$category"; then
        bad "$f" "log JSON khác mong đợi"
    elif [ -n "$expected" ]; then
        cut -d: -f2- "$tmp/stderr" >"$tmp/diagnostics"
        if diff -u "$expected" "$tmp/diagnostics"; then ok "$f"
        else bad "$f" "chẩn đoán khác mong đợi"; fi
    else
        ok "$f (dừng trước kiểm tra ngữ nghĩa)"
    fi
}

check_missing_source() {
    "$BIN" "$tmp/missing_output.upl" >"$tmp/stdout" 2>"$tmp/stderr"
    if [ "$?" -eq 2 ] && check_log "$tmp/missing_output.log" missing_output.upl failed OTH; then
        ok "log khi không đọc được nguồn"
    else
        bad "log khi không đọc được nguồn" "cần mã thoát 2 và lỗi OTH"
    fi
}

check_missing_jasmin() {
    local base="$tmp/missing_jasmin"
    cp tests/phase2/jvm/test05_log_jvm.upl "$base.upl" || exit 2
    PATH="$tmp/no-tools" "$BIN" "$base.upl" >"$tmp/stdout" 2>"$tmp/stderr"
    if [ "$?" -eq 2 ] && [ -s "$base.tac" ] && [ -s "$base.j" ] &&
       [ ! -e "$base.class" ] && check_log "$base.log" missing_jasmin.upl failed JVM; then
        ok "log khi thiếu Jasmin"
    else
        bad "log khi thiếu Jasmin" "cần lỗi JVM và giữ TAC, Jasmin"
    fi
}

echo "== Phase 1 / Lexer =="
check_valid tests/phase1/lexer/valid --tokens
check_errors tests/phase1/lexer/errors --tokens

echo "== Phase 1 / Parser =="
check_valid tests/phase1/parser/valid --parse
check_errors tests/phase1/parser/errors --parse

tmp=$(mktemp -d) || exit 2
trap 'rm -rf -- "$tmp"' EXIT
echo "== Phase 2 / Semantic =="
if command -v jasmin >/dev/null; then
    for f in tests/phase2/semantic/valid/*_semantic.upl; do
        check_semantic_valid "$f"
    done
fi
for f in tests/phase2/semantic/errors/*_semantic.upl; do
    compile_with_errors "$f" SEM "${f%.upl}.err"
done

echo "== Phase 2 / JVM và log =="
if ! command -v java >/dev/null || ! command -v jasmin >/dev/null; then
    bad "JVM" "cần java và jasmin trong PATH"
else
    for f in tests/phase2/jvm/*_jvm.upl; do
        compile_and_run "$f"
    done
    check_display --tac
    check_display --bytecode
    check_display -bytecode
fi
compile_with_errors tests/phase1/lexer/errors/05_invalid_character_lexer.upl LEX
compile_with_errors tests/phase1/parser/errors/01_missing_then_parser.upl SYN
check_missing_source
check_missing_jasmin

echo "Passed: $pass, Failed: $fail"
[ "$fail" -eq 0 ]
