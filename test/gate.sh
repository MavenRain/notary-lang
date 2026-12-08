#!/bin/sh
# The kit gate. `make check` runs it from the kit directory after the build.
set -eu
fail=0
count=0
# kit LIST FILE prints --kit when FILE is a line of LIST. A row whose text uses a
# kit name or a Nat or word literal is a kit row (orbit-lang S3); the others run
# in guest mode.
kit() {
  if [ -f "$1" ] && rg -q -x -F "$2" "$1"; then echo --kit; fi
}
for prog in examples/*.lang; do
  out=$(build/langc $(kit examples/kit.txt "${prog#examples/}") check "$prog" 2>&1) || true
  count=$((count + 1))
  if [ "$out" != "ok" ]; then
    echo "FAIL $prog: $out"
    fail=$((fail + 1))
  fi
done
echo "examples: $count checked, $fail failed"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/langc-gate.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
awk 'BEGIN { printf "def deep : Nat := " } { } END {
  for (i = 0; i < 1100; i++) printf "("; printf "1"; for (i = 0; i < 1100; i++) printf ")"; print "" }' </dev/null >"$tmp/deep.lang"

# refusals DIR LABEL: each line of DIR/expect.txt is `FILE CODE`. `langc check`
# must exit 1 and print `langc: CODE: ...` on stderr.
refusals() {
  checked=0
  while read -r file code; do
    path="$1/$file"
    [ "$file" = "deep.lang" ] && path="$tmp/deep.lang"
    status=0
    build/langc $(kit "$1/kit.txt" "$file") check "$path" 2>"$tmp/err" >/dev/null || status=$?
    first=$(head -n 1 "$tmp/err")
    checked=$((checked + 1))
    case "$status:$first" in
      "1:langc: $code: "*) ;;
      *) echo "FAIL $file: want exit 1 and $code, got exit $status: $first"; fail=$((fail + 1)) ;;
    esac
  done <"$1/expect.txt"
  echo "$2 refusals: $checked checked"
}
refusals test/parse parse
refusals test/check check

# A REFUSE_KIT row refuses a kit item in guest mode only: `langc --kit check`
# must print ok.
kit_only=0
while read -r file code; do
  [ "$code" = "REFUSE_KIT" ] || continue
  status=0
  out=$(build/langc --kit check "test/check/$file" 2>&1) || status=$?
  kit_only=$((kit_only + 1))
  if [ "$status:$out" != "0:ok" ]; then
    echo "FAIL $file: want ok under --kit, got exit $status: $out"
    fail=$((fail + 1))
  fi
done <test/check/expect.txt
echo "kit-only refusals: $kit_only checked"

# A refl refusal shows both normal forms.
build/langc $(kit test/check/kit.txt bad-refl.lang) check test/check/bad-refl.lang 2>"$tmp/err" >/dev/null || true
if ! rg -q -F 'the path at i1 is some 1201, but the type needs some 1200' "$tmp/err"; then
  echo "FAIL bad-refl.lang: the message does not show both normal forms"
  fail=$((fail + 1))
fi

# A REFUSE_TIME refusal names the op-count form.
build/langc $(kit test/check/kit.txt time-block.lang) check test/check/time-block.lang 2>"$tmp/err" >/dev/null || true
if rg -q -F 'count operations: a position is `len r` (an OpPos) and a deadline is a count of later operations' "$tmp/err"; then
  echo "time hint: 1 checked"
else
  echo "FAIL time-block.lang: the message does not name the op-count form"
  fail=$((fail + 1))
fi

# Each line of test/eval/expect.txt is `FILE NAME [ARGS] => OUTPUT`. `langc eval`
# must exit 0 and print OUTPUT.
evals=0
while IFS= read -r line; do
  want=${line#* => }
  set -- ${line%% => *}
  file=$1
  name=$2
  shift 2
  status=0
  got=$(build/langc $(kit examples/kit.txt "$file.lang") eval "examples/$file.lang" "$name" "$@" 2>"$tmp/err") || status=$?
  first=$(head -n 1 "$tmp/err")
  evals=$((evals + 1))
  case "$status|$got|$first" in
    "0|$want|"*) ;;
    *) echo "FAIL eval $file $name: want $want, got exit $status: $got $first"; fail=$((fail + 1)) ;;
  esac
done <test/eval/expect.txt
echo "evals: $evals checked"

# eval_refused STATUS CODE NAME [ARGS]: `langc --kit eval examples/entries.lang
# NAME ARGS` must exit STATUS and print `langc: CODE: NAME: ...` on stderr.
eval_refused() {
  want_status=$1
  code=$2
  shift 2
  status=0
  build/langc --kit eval examples/entries.lang "$@" 2>"$tmp/err" >/dev/null || status=$?
  case "$status:$(head -n 1 "$tmp/err")" in
    "$want_status:langc: $code: $1: "*) ;;
    *) echo "FAIL eval $*: want exit $want_status and $code, got exit $status"; fail=$((fail + 1)) ;;
  esac
}
eval_refused 2 EVAL_ARGS addPrice 1
eval_refused 2 EVAL_ARGS addPrice x 1
eval_refused 2 EVAL_ARGS addPrice 18446744073709551616 1
eval_refused 2 EVAL_ARGS pick 2 x 9
eval_refused 1 EVAL_ENTRY nope

# The target (S3). The Wasm writer is in the build: `langc build
# examples/functions.lang` must exit 0 and write a module that wasm-validate
# accepts.
builds=0
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang -o "$tmp/functions.wasm" 2>"$tmp/err" || status=$?
builds=$((builds + 1))
if [ "$status" -ne 0 ] || ! wasm-validate "$tmp/functions.wasm" 2>>"$tmp/err"; then
  echo "FAIL build functions: want exit 0 and a valid module, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
echo "builds: $builds checked"

# The IR: each example lowers, with one func line for each line of
# `langc abi`. functions.lang must retain at least one entry.
irs=0
for f in examples/*.lang; do
  status=0
  build/langc $(kit examples/kit.txt "${f#examples/}") ir "$f" >"$tmp/ir.txt" 2>"$tmp/ir.err" || status=$?
  irs=$((irs + 1))
  funcs=$(rg -c '^func ' "$tmp/ir.txt" || echo 0)
  entries=$(build/langc $(kit examples/kit.txt "${f#examples/}") abi "$f" | rg -c '.' || echo 0)
  [ "$status" -eq 0 ] && [ "$funcs" -eq "$entries" ] || { echo "FAIL ir $f: exit $status, $funcs funcs for $entries entries: $(head -n 1 "$tmp/ir.err")"; fail=$((fail + 1)); }
  if [ "$f" = examples/functions.lang ] && [ "$funcs" -eq 0 ]; then
    echo "FAIL ir functions: no entries"
    fail=$((fail + 1))
  fi
done
echo "ir: $irs lowered"

# The IR refusals (S3): `langc --kit check` must accept each file, and
# `langc --kit ir` must exit 1 and print `langc: ` and the given text first.
# closure.lang gives a function value at run time (REFUSE_RUNTIME_CLOSURE).
# kmap.lang uses a KMap operation at run time (a refuse() arm of lower.c).
# tree.lang folds a tree that exists only at run time (REFUSE_RUNTIME_TREE).
# spine.lang walks lists that exist only at run time, so its heap use has no
# static bound (S3).
irrefusals=0
ir_refused() {
  status=0
  build/langc --kit check "test/ir/$1" > /dev/null 2>&1 || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL $1: check exit $status"; fail=$((fail + 1)); }
  status=0
  first=$(build/langc --kit ir "test/ir/$1" 2>&1 > /dev/null) || status=$?
  case "$status:$first" in
    "1:langc: $2"*) ;;
    *) echo "FAIL $1: want exit 1 and $2, got exit $status: $first"; fail=$((fail + 1)) ;;
  esac
  irrefusals=$((irrefusals + 1))
}
ir_refused closure.lang "REFUSE_RUNTIME_CLOSURE: bad: "
ir_refused kmap.lang "REFUSE_LOWER: got: the Wasm host does not lower an elim, KMap"
ir_refused tree.lang "REFUSE_RUNTIME_TREE: tips: "
ir_refused spine.lang "REFUSE_LOWER: trapHead: heap use has no static bound"
ir_refused lazy.lang "REFUSE_LOWER: lazy: heap use has no static bound"
ir_refused hop.lang "REFUSE_LOWER: hopDepth: a recursive fold over a block of families"
ir_refused fhe.lang "REFUSE_LOWER: fheEntry: the Wasm host does not lower an FHE operation"
ir_refused mpc.lang "REFUSE_LOWER: mpcEntry: the Wasm host does not lower an MPC operation"
ir_refused gov.lang "REFUSE_LOWER: govEntry: the Wasm host does not lower a governance operation"
ir_refused gov-val.lang "REFUSE_LOWER: govValEntry: the Wasm host does not lower a governance operation"
echo "ir refusals: $irrefusals checked"

# The IR lowerings (S3): `langc
# --kit check` must accept each file and `langc --kit ir` must exit 0. The
# IR text of natops.lang and of block.lang (S3) must be
# test/ir/natops.ir and test/ir/block.ir (golden files: a change of the
# lowering changes the text).
irlowered=0
ir_lowered() {
  status=0
  build/langc --kit check "test/ir/$1" > /dev/null 2>&1 || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL $1: check exit $status"; fail=$((fail + 1)); }
  status=0
  build/langc --kit ir "test/ir/$1" >"$tmp/$1.ir" 2>"$tmp/ir.err" || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL $1: want ir exit 0, got exit $status: $(head -n 1 "$tmp/ir.err")"; fail=$((fail + 1)); }
  irlowered=$((irlowered + 1))
}
ir_lowered natops.lang
cmp -s "$tmp/natops.lang.ir" test/ir/natops.ir || { echo "FAIL natops.lang: the IR text is not test/ir/natops.ir"; fail=$((fail + 1)); }
ir_lowered block.lang
cmp -s "$tmp/block.lang.ir" test/ir/block.ir || { echo "FAIL block.lang: the IR text is not test/ir/block.ir"; fail=$((fail + 1)); }
echo "ir lowerings: $irlowered lowered"

# The writer (S3): `langc --kit build
# test/ir/natops.lang` must exit 0 and write a module that wasm-validate
# accepts. In `wasm-objdump -x`, memory 0 must have 1 page (minimum =
# maximum = the pages of the largest heap bound, at least 1). The module of
# examples/functions.lang (the builds rows) has 0 heap words: its memory 0
# must also have 1 page. The Wasm runs and the differential lines run node:
# they are in the Wasm block below.

status=0
build/langc --kit build test/ir/natops.lang -o "$tmp/natops.wasm" 2>"$tmp/err" || status=$?
if [ "$status" -ne 0 ] || ! wasm-validate "$tmp/natops.wasm" 2>>"$tmp/err"; then
  echo "FAIL build natops: want exit 0 and a valid module, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
# The module of test/ir/block.lang (S3): the same build
# check. The notrap row below uses it.
status=0
build/langc --kit build test/ir/block.lang -o "$tmp/block.wasm" 2>"$tmp/err" || status=$?
if [ "$status" -ne 0 ] || ! wasm-validate "$tmp/block.wasm" 2>>"$tmp/err"; then
  echo "FAIL build block: want exit 0 and a valid module, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
# The module of examples/state-no-history.lang: build lowers a
# state family as a plain family. The same build check; the notrap row
# below uses it. Its differential row is in the Wasm block below.
status=0
build/langc $(kit examples/kit.txt state-no-history.lang) build examples/state-no-history.lang -o "$tmp/state-no-history.wasm" 2>"$tmp/err" || status=$?
if [ "$status" -ne 0 ] || ! wasm-validate "$tmp/state-no-history.wasm" 2>>"$tmp/err"; then
  echo "FAIL build state-no-history: want exit 0 and a valid module, got exit $status: $(head -n 1 "$tmp/err")"
  fail=$((fail + 1))
fi
for mod in natops functions; do
  wasm-objdump -x "$tmp/$mod.wasm" 2>/dev/null | rg -q -x -F ' - memory[0] pages: initial=1 max=1' ||
    { echo "FAIL $mod.wasm: memory 0 is not initial=1 max=1"; fail=$((fail + 1)); }
done
# build/notraptool (test/notraptool.c, S3) must accept the
# modules of natops.lang, block.lang, functions.lang and
# state-no-history.lang: exit 0 and no output. It fails a module with unreachable, memory.grow, an opcode that
# is not in src/wasmop.h, an i64.div_u or i64.rem_u with no divisor guard,
# or a memory with no maximum or a maximum that is not the minimum.
notrapmods=0
for mod in natops block functions state-no-history; do
  notrapmods=$((notrapmods + 1))
  status=0
  got=$(build/notraptool "$tmp/$mod.wasm" 2>&1) || status=$?
  [ "$status" -eq 0 ] && [ -z "$got" ] ||
    { echo "FAIL notrap $mod.wasm: want exit 0 and no output, got exit $status: $got"; fail=$((fail + 1)); }
done
echo "notrap modules: $notrapmods checked"
# The bad rows (S3): each line of test/notrap/bad/expect.txt is
# `NAME MESSAGE`. wat2wasm makes $tmp/NAME.wasm from test/notrap/bad/NAME.wat.
# build/notraptool must exit 1 and print the one line
# `notraptool: $tmp/NAME.wasm: MESSAGE`.
notrapbad=0
while read -r name msg; do
  notrapbad=$((notrapbad + 1))
  status=0
  got=$(wat2wasm "test/notrap/bad/$name.wat" -o "$tmp/$name.wasm" 2>&1 && build/notraptool "$tmp/$name.wasm" 2>&1) || status=$?
  [ "$status" -eq 1 ] && [ "$got" = "notraptool: $tmp/$name.wasm: $msg" ] ||
    { echo "FAIL notrap bad $name: want exit 1 and $msg, got exit $status: $got"; fail=$((fail + 1)); }
done <test/notrap/bad/expect.txt
echo "notrap bad rows: $notrapbad checked"
# The kit evals of test/ir/spine.lang at 4. Each line is `NAME VALUE`.
spineevals=0
while read -r name want; do
  got=$(build/langc --kit eval test/ir/spine.lang "$name" 4 2>&1) || got="exit $?: $got"
  spineevals=$((spineevals + 1))
  [ "$got" = "$want" ] || { echo "FAIL spine $name 4: want $want, got $got"; fail=$((fail + 1)); }
done <<'EOF'
foldOnes 8
mapUp 20
bindUp 50
filterUp 3
trapHead 1
trapSum 3
filterTrap 7
bindTrap 1
sizeSum 20
sizeTrap 4
EOF
echo "spine evals: $spineevals checked"

# Target grid (S5 U2/U3): per-target column runner (Wasm and C99 via cc, tcc
# and clang UBSan, native via libtcc, and ES module). On the grid of
# test/grid.awk, each target column gives the same result as `langc eval` for
# each entry. A trap, throw, signal or nonzero exit on either side fails
# (Q-S2-5 (a)). The stderr of eval stays separate from stdout. A file in
# test/ir/ takes --kit.
wasms=0
c99s=0
ubmods=0
ubsanmods=0
ubsanreports=0
natives=0
esms=0
esmmods=0
riscvs=0
cases=0
mismatches=0
difkit() {
  case "$1" in
    test/ir/*) echo --kit ;;
    *) kit examples/kit.txt "$(basename "$1")" ;;
  esac
}
grid_col_wasm() {
  gw_file="$1"
  gw_base="$2"
  gw_out="$3"
  gw_w="$tmp/$gw_base.wasm"
  wasms=$((wasms + 1))
  if ! build/langc $(difkit "$gw_file") build "$gw_file" -o "$gw_w" 2>"$tmp/w.err" ||
    ! wasm-validate "$gw_w" 2>>"$tmp/w.err" ||
    ! build/notraptool "$gw_w" 2>>"$tmp/w.err" ||
    ! wasm-objdump -x "$gw_w" >/dev/null 2>>"$tmp/w.err"; then
    echo "FAIL wasm $gw_file: $(head -n 1 "$tmp/w.err")"
    fail=$((fail + 1))
    return 1
  fi
  if ! node test/run-wasm.mjs "$gw_w" - <"$tmp/cases.txt" >"$gw_out" 2>"$tmp/w.err"; then
    echo "FAIL node $gw_file: $(head -n 1 "$tmp/w.err")"
    fail=$((fail + 1))
    return 1
  fi
  return 0
}
grid_col_c99_cc() {
  gcc_file="$1"
  gcc_base="$2"
  gcc_out="$3"
  gcc_c="$tmp/$gcc_base.c"
  gcc_bin="$tmp/$gcc_base.c99-cc"
  c99_cc_built=0
  if ! build/langc $(difkit "$gcc_file") build "$gcc_file" --c99 "$gcc_c" 2>"$tmp/c.err"; then
    echo "FAIL c99 emit $gcc_file: $(head -n 1 "$tmp/c.err")"
    fail=$((fail + 1))
    return 1
  fi
  ubmods=$((ubmods + 1))
  gcc_ub_rc=0
  gcc_ub=$(build/ubtool "$gcc_c" 2>&1) || gcc_ub_rc=$?
  if [ "$gcc_ub_rc" -ne 0 ] || [ -n "$gcc_ub" ]; then
    echo "FAIL ub $gcc_file: want exit 0 and no output, got exit $gcc_ub_rc: $gcc_ub"
    fail=$((fail + 1))
    return 1
  fi
  if ! cc -std=c99 -Wall -Wextra -Werror "$gcc_c" -o "$gcc_bin" 2>"$tmp/c.err"; then
    echo "FAIL c99-cc build $gcc_file: $(head -n 1 "$tmp/c.err")"
    fail=$((fail + 1))
    return 1
  fi
  c99_cc_built=1
  if ! "$gcc_bin" <"$tmp/cases.txt" >"$gcc_out" 2>"$tmp/c.err"; then
    echo "FAIL c99-cc run $gcc_file: $(head -n 1 "$tmp/c.err")"
    fail=$((fail + 1))
    return 1
  fi
  return 0
}
grid_col_c99_tcc() {
  gct_file="$1"
  gct_base="$2"
  gct_out="$3"
  gct_c="$tmp/$gct_base.c"
  gct_bin="$tmp/$gct_base.c99-tcc"
  [ -f "$gct_c" ] || return 1
  if ! tcc -std=c99 -Wall -Werror "$gct_c" -o "$gct_bin" 2>"$tmp/c.err"; then
    echo "FAIL c99-tcc build $gct_file: $(head -n 1 "$tmp/c.err")"
    fail=$((fail + 1))
    return 1
  fi
  if [ "$c99_cc_built" -eq 1 ]; then
    c99s=$((c99s + 1))
  fi
  if ! "$gct_bin" <"$tmp/cases.txt" >"$gct_out" 2>"$tmp/c.err"; then
    echo "FAIL c99-tcc run $gct_file: $(head -n 1 "$tmp/c.err")"
    fail=$((fail + 1))
    return 1
  fi
  return 0
}
grid_col_c99_ubsan() {
  gcu_file="$1"
  gcu_base="$2"
  gcu_out="$3"
  gcu_c="$tmp/$gcu_base.c"
  gcu_bin="$tmp/$gcu_base.c99-ubsan"
  [ -f "$gcu_c" ] || return 1
  if ! clang -std=c99 -fsanitize=undefined,integer -fno-sanitize=unsigned-integer-overflow -fno-sanitize-recover=all "$gcu_c" -o "$gcu_bin" 2>"$tmp/ub.err"; then
    echo "FAIL ubsan build $gcu_file: $(head -n 1 "$tmp/ub.err")"
    fail=$((fail + 1))
    return 1
  fi
  ubsanmods=$((ubsanmods + 1))
  if ! "$gcu_bin" <"$tmp/cases.txt" >"$gcu_out" 2>"$tmp/ub.err" || [ -s "$tmp/ub.err" ]; then
    ubsanreports=$((ubsanreports + 1))
    echo "FAIL ubsan run $gcu_file: $(head -n 1 "$tmp/ub.err")"
    fail=$((fail + 1))
    return 1
  fi
  return 0
}
grid_col_native() {
  gn_file="$1"
  gn_base="$2"
  gn_out="$3"
  gn_bin="$tmp/$gn_base.native"
  if ! build/langc $(difkit "$gn_file") build "$gn_file" --native "$gn_bin" 2>"$tmp/n.err"; then
    echo "FAIL native build $gn_file: $(head -n 1 "$tmp/n.err")"
    fail=$((fail + 1))
    return 1
  fi
  natives=$((natives + 1))
  if ! "$gn_bin" <"$tmp/cases.txt" >"$gn_out" 2>"$tmp/n.err"; then
    echo "FAIL native run $gn_file: $(head -n 1 "$tmp/n.err")"
    fail=$((fail + 1))
    return 1
  fi
  return 0
}
grid_col_esm() {
  ge_file="$1"
  ge_base="$2"
  ge_out="$3"
  ge_mjs="$tmp/$ge_base.mjs"
  if ! build/langc $(difkit "$ge_file") build "$ge_file" --esm "$ge_mjs" 2>"$tmp/e.err"; then
    echo "FAIL esm emit $ge_file: $(head -n 1 "$tmp/e.err")"
    fail=$((fail + 1))
    return 1
  fi
  esms=$((esms + 1))
  esmmods=$((esmmods + 1))
  ge_sc_rc=0
  ge_sc=$(build/esmtool "$ge_mjs" 2>&1) || ge_sc_rc=$?
  if [ "$ge_sc_rc" -ne 0 ] || [ -n "$ge_sc" ]; then
    echo "FAIL esm scan $ge_file: want exit 0 and no output, got exit $ge_sc_rc: $ge_sc"
    fail=$((fail + 1))
    return 1
  fi
  if ! node test/run-esm.mjs "$ge_mjs" - <"$tmp/cases.txt" >"$ge_out" 2>"$tmp/e.err"; then
    echo "FAIL esm run $ge_file: $(head -n 1 "$tmp/e.err")"
    fail=$((fail + 1))
    return 1
  fi
  return 0
}
grid_col_riscv() {
  gr_file="$1"
  gr_base="$2"
  gr_out="$3"
  gr_elf="$tmp/$gr_base.elf"
  if ! build/langc $(difkit "$gr_file") build "$gr_file" --riscv "$gr_elf" 2>"$tmp/rv.err"; then
    echo "FAIL riscv emit $gr_file: $(head -n 1 "$tmp/rv.err")"
    fail=$((fail + 1))
    return 1
  fi
  gr_ck_rc=0
  gr_ck=$(build/rvtool "$gr_elf" --check 2>&1) || gr_ck_rc=$?
  if [ "$gr_ck_rc" -ne 0 ]; then
    echo "FAIL riscv check $gr_file: want exit 0, got exit $gr_ck_rc: $gr_ck"
    fail=$((fail + 1))
    return 1
  fi
  riscvs=$((riscvs + 1))
  if ! build/rvtool "$gr_elf" --run <"$tmp/cases.txt" >"$gr_out" 2>"$tmp/rv.err"; then
    echo "FAIL riscv run $gr_file: $(head -n 1 "$tmp/rv.err")"
    fail=$((fail + 1))
    return 1
  fi
  return 0
}
grid_col() {
  gc_target="$1"
  gc_file="$2"
  gc_base="$3"
  gc_got="$tmp/got-$gc_target.txt"
  case "$gc_target" in
    wasm) grid_col_wasm "$gc_file" "$gc_base" "$gc_got" || return 0 ;;
    c99-cc) grid_col_c99_cc "$gc_file" "$gc_base" "$gc_got" || return 0 ;;
    c99-tcc) grid_col_c99_tcc "$gc_file" "$gc_base" "$gc_got" || return 0 ;;
    c99-ubsan) grid_col_c99_ubsan "$gc_file" "$gc_base" "$gc_got" || return 0 ;;
    native) grid_col_native "$gc_file" "$gc_base" "$gc_got" || return 0 ;;
    esm) grid_col_esm "$gc_file" "$gc_base" "$gc_got" || return 0 ;;
    riscv) grid_col_riscv "$gc_file" "$gc_base" "$gc_got" || return 0 ;;
    *) echo "FAIL grid target $gc_target: unknown"; fail=$((fail + 1)); return 0 ;;
  esac
  paste -d '|' "$tmp/cases.txt" "$tmp/want.txt" "$gc_got" |
    awk -F '|' '$2 == "trap" || $3 == "trap" || $2 == "throw" || $3 == "throw" || $2 != $3' >"$tmp/bad.txt"
  gc_bad=$(rg -c '.' "$tmp/bad.txt" || echo 0)
  mismatches=$((mismatches + gc_bad))
  [ "$gc_bad" -eq 0 ] || { echo "FAIL differential $gc_target $gc_file: $gc_bad mismatches, first $(head -n 1 "$tmp/bad.txt")"; fail=$((fail + 1)); }
}
grid_targets="wasm c99-cc c99-tcc c99-ubsan native esm riscv"
for f in examples/*.lang test/ir/natops.lang test/ir/block.lang test/ir/proof-trap.lang; do
  grid_base=$(basename "$f" .lang)
  if ! build/langc $(difkit "$f") ir "$f" >"$tmp/grid.ir" 2>"$tmp/ir.err"; then
    echo "FAIL differential IR $f: $(head -n 1 "$tmp/ir.err")"
    fail=$((fail + 1))
    continue
  fi
  awk -f test/grid.awk "$tmp/grid.ir" >"$tmp/cases.txt"
  : >"$tmp/want.txt"
  while read -r call; do
    status=0
    want=$(build/langc $(difkit "$f") eval "$f" $call 2>/dev/null) || status=$?
    [ "$status" -eq 0 ] || want="eval-exit-$status"
    echo "$want" >>"$tmp/want.txt"
  done <"$tmp/cases.txt"
  cases=$((cases + $(rg -c '.' "$tmp/cases.txt" || echo 0)))
  for grid_t in $grid_targets; do
    grid_col "$grid_t" "$f" "$grid_base"
  done
done
echo "wasm: $wasms modules valid"
echo "c99: $c99s modules built"
echo "ub modules: $ubmods checked"
echo "ubsan: $ubsanmods modules, $ubsanreports reports"
echo "native: $natives built"
echo "esm: $esms modules"
echo "esm modules: $esmmods checked"
echo "riscv: $riscvs modules checked"
echo "differential: $cases cases x 5 targets, $mismatches mismatches"
# The UB scanner bad rows (S5 U3): each line of test/ub/bad/expect.txt is
# `NAME MESSAGE`. build/ubtool must exit 1 and print
# `ubtool: test/ub/bad/NAME.c: MESSAGE`.
ubbad=0
while read -r name msg; do
  ubbad=$((ubbad + 1))
  status=0
  got=$(build/ubtool "test/ub/bad/$name.c" 2>&1) || status=$?
  [ "$status" -eq 1 ] && [ "$got" = "ubtool: test/ub/bad/$name.c: $msg" ] ||
    { echo "FAIL ub bad $name: want exit 1 and $msg, got exit $status: $got"; fail=$((fail + 1)); }
done <test/ub/bad/expect.txt
echo "ub bad rows: $ubbad checked"
# The ES module scanner bad rows (S5 U4): each line of test/esm/bad/expect.txt
# is `NAME MESSAGE`. build/esmtool must exit 1 and print
# `esmtool: test/esm/bad/NAME.mjs: MESSAGE`.
esmbad=0
while read -r name msg; do
  esmbad=$((esmbad + 1))
  status=0
  got=$(build/esmtool "test/esm/bad/$name.mjs" 2>&1) || status=$?
  [ "$status" -eq 1 ] && [ "$got" = "esmtool: test/esm/bad/$name.mjs: $msg" ] ||
    { echo "FAIL esm bad $name: want exit 1 and $msg, got exit $status: $got"; fail=$((fail + 1)); }
done <test/esm/bad/expect.txt
echo "esm bad rows: $esmbad checked"
# T-5 (Q-S2-9 (b), Q-S2-11): a Flag argument of 2 or more is a typed Refused
# result. The entry returns the status 1 and the value 0, and each target prints
# Refused, as `langc eval` does. Kill row of M7 (the status is always 0).
got=$(node test/run-wasm.mjs "$tmp/entries.wasm" pick 2 4 9 2>&1) || true
[ "$got" = "Refused" ] || { echo "FAIL wasm pick 2 4 9: want Refused, got $got"; fail=$((fail + 1)); }
for c99bin in c99-cc c99-tcc c99-ubsan native; do
  status=0
  got=$(printf 'pick 2 4 9\n' | "$tmp/entries.$c99bin" 2>&1) || status=$?
  [ "$status" -eq 0 ] && [ "$got" = "Refused" ] || { echo "FAIL $c99bin pick 2 4 9: want exit 0 and Refused, got exit $status: $got"; fail=$((fail + 1)); }
done
status=0
got=$(node test/run-esm.mjs "$tmp/entries.mjs" pick 2 4 9 2>&1) || status=$?
[ "$status" -eq 0 ] && [ "$got" = "Refused" ] || { echo "FAIL esm pick 2 4 9: want exit 0 and Refused, got exit $status: $got"; fail=$((fail + 1)); }
status=0
got=$(printf 'pick 2 4 9\n' | build/rvtool "$tmp/entries.elf" --run 2>&1) || status=$?
[ "$status" -eq 0 ] && [ "$got" = "Refused" ] || { echo "FAIL riscv pick 2 4 9: want exit 0 and Refused, got exit $status: $got"; fail=$((fail + 1)); }
# S5 U5 (ESM nl_word asUintN): a 2^64 word argument wraps modulo 2^64 to 0 on
# every target (Wasm i64, C99/native uint64_t, ESM nl_word BigInt.asUintN(64)),
# so addOr 18446744073709551616 1 gives 1 on all targets. Kill row of M5.
status=0
got=$(node test/run-wasm.mjs "$tmp/fits.wasm" addOr 18446744073709551616 1 2>&1) || status=$?
[ "$status" -eq 0 ] && [ "$got" = "1" ] || { echo "FAIL wasm addOr 2^64 1: want exit 0 and 1, got exit $status: $got"; fail=$((fail + 1)); }
for c99bin in c99-cc c99-tcc c99-ubsan native; do
  status=0
  got=$(printf 'addOr 18446744073709551616 1\n' | "$tmp/fits.$c99bin" 2>&1) || status=$?
  [ "$status" -eq 0 ] && [ "$got" = "1" ] || { echo "FAIL $c99bin addOr 2^64 1: want exit 0 and 1, got exit $status: $got"; fail=$((fail + 1)); }
done
status=0
got=$(node test/run-esm.mjs "$tmp/fits.mjs" addOr 18446744073709551616 1 2>&1) || status=$?
[ "$status" -eq 0 ] && [ "$got" = "1" ] || { echo "FAIL esm addOr 2^64 1: want exit 0 and 1, got exit $status: $got"; fail=$((fail + 1)); }
status=0
got=$(printf 'addOr 18446744073709551616 1\n' | build/rvtool "$tmp/fits.elf" --run 2>&1) || status=$?
[ "$status" -eq 0 ] && [ "$got" = "1" ] || { echo "FAIL riscv addOr 2^64 1: want exit 0 and 1, got exit $status: $got"; fail=$((fail + 1)); }
# S8 U3 (H1, S8 U2 design sec 9): missing hint, out-of-range entry index (99),
# and wrong argument count (pick 2 for arity 3) commit status 2 and value 0
# instead of trapping. Kill rows of the H1 entry dispatcher bounds checks.
status=0
got=$(build/rvtool "$tmp/entries.elf" --no-hint 2>&1) || status=$?
[ "$status" -eq 0 ] && [ "$got" = "status 2" ] || { echo "FAIL riscv H1 --no-hint: want exit 0 and status 2, got exit $status: $got"; fail=$((fail + 1)); }
status=0
got=$(build/rvtool "$tmp/entries.elf" --raw-hint 6300000000000000 2>&1) || status=$?
[ "$status" -eq 0 ] && [ "$got" = "status 2" ] || { echo "FAIL riscv H1 --raw-hint 99: want exit 0 and status 2, got exit $status: $got"; fail=$((fail + 1)); }
status=0
got=$(printf 'pick 2\n' | build/rvtool "$tmp/entries.elf" --run 2>&1) || status=$?
[ "$status" -eq 0 ] && [ "$got" = "status 2" ] || { echo "FAIL riscv H1 pick 2: want exit 0 and status 2, got exit $status: $got"; fail=$((fail + 1)); }
# S4 --c99, --native, --esm refusal rows (Q-S5-2): lowering refuses S4 ops
# before any writer runs.
status=0
rm -f "$tmp/s4-op.c"
build/langc --kit build test/ir/s4-op.lang --c99 "$tmp/s4-op.c" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "1:langc: REFUSE_LOWER: useBool: "*)
    [ ! -e "$tmp/s4-op.c" ] || { echo "FAIL s4 --c99 refusal: writer created output file"; fail=$((fail + 1)); } ;;
  *) echo "FAIL s4 --c99 refusal: want exit 1 and REFUSE_LOWER, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
rm -f "$tmp/s4-op.native"
build/langc --kit build test/ir/s4-op.lang --native "$tmp/s4-op.native" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "1:langc: REFUSE_LOWER: useBool: "*)
    [ ! -e "$tmp/s4-op.native" ] || { echo "FAIL s4 --native refusal: writer created output file"; fail=$((fail + 1)); } ;;
  *) echo "FAIL s4 --native refusal: want exit 1 and REFUSE_LOWER, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
rm -f "$tmp/s4-op.mjs"
build/langc --kit build test/ir/s4-op.lang --esm "$tmp/s4-op.mjs" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "1:langc: REFUSE_LOWER: useBool: "*)
    [ ! -e "$tmp/s4-op.mjs" ] || { echo "FAIL s4 --esm refusal: writer created output file"; fail=$((fail + 1)); } ;;
  *) echo "FAIL s4 --esm refusal: want exit 1 and REFUSE_LOWER, got $status: $first"; fail=$((fail + 1)) ;;
esac
# BUILD_TCC refusal row (S5 U4): --native to a missing directory fails inside
# libtcc and prints langc: BUILD_TCC:.
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --native "$tmp/no-such-dir/out.native" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "1:langc: BUILD_TCC: -: "*) ;;
  *) echo "FAIL native BUILD_TCC: want exit 1 and BUILD_TCC, got $status: $first"; fail=$((fail + 1)) ;;
esac

status=0
build/langc 2>/dev/null || status=$?
[ "$status" -eq 2 ] || { echo "FAIL usage: want exit 2, got $status"; fail=$((fail + 1)); }
status=0
build/langc --kit 2>/dev/null || status=$?
[ "$status" -eq 2 ] || { echo "FAIL usage --kit: want exit 2, got $status"; fail=$((fail + 1)); }
status=0
build/langc check "$tmp/missing.lang" 2>/dev/null || status=$?
[ "$status" -eq 2 ] || { echo "FAIL missing file: want exit 2, got $status"; fail=$((fail + 1)); }
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang -o "$tmp/a.wasm" -o "$tmp/b.wasm" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: build takes one target"*) ;;
  *) echo "FAIL usage build two targets: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --bogus "$tmp/a.wasm" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: unknown build argument '--bogus'"*) ;;
  *) echo "FAIL usage build unknown flag: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang -o "$tmp/a.wasm" --c99 "$tmp/b.c" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: build takes one target"*) ;;
  *) echo "FAIL usage build -o --c99: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --c99 "$tmp/b.c" --runtime 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: --runtime is valid only with -o OUT"*) ;;
  *) echo "FAIL usage build --c99 --runtime: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --esm "$tmp/b.mjs" --runtime 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: --runtime is valid only with -o OUT"*) ;;
  *) echo "FAIL usage build --esm --runtime: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --native "$tmp/b.native" --runtime 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: --runtime is valid only with -o OUT"*) ;;
  *) echo "FAIL usage build --native --runtime: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --esm "$tmp/a.mjs" --native "$tmp/b.native" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: build takes one target"*) ;;
  *) echo "FAIL usage build --esm --native: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang -o "$tmp/a.wasm" --esm "$tmp/b.mjs" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: build takes one target"*) ;;
  *) echo "FAIL usage build -o --esm: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --c99 "$tmp/a.c" --native "$tmp/b.native" 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: build takes one target"*) ;;
  *) echo "FAIL usage build --c99 --native: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang 2>"$tmp/u.err" || status=$?
first=$(head -n 1 "$tmp/u.err")
case "$status:$first" in
  "2:langc: USAGE: -: build takes one of -o OUT, --c99 OUT, --esm OUT, --native OUT, --plonkish OUT, --air OUT, --fhe OUT, --mpc OUT, --riscv OUT and --gov OUT"*) ;;
  *) echo "FAIL usage build no target: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac

# The SQLite probe: the engine builds with TinyCC, and the schema draft of
# docs/PLAN.md section 3 keeps one defs row.
status=0
got=$(build/probe/sqlite-probe "$tmp/notary.db" 2>&1) || status=$?
case "$status:$got" in
  "0:PROBE OK "*) echo "sqlite: $got" ;;
  *) echo "FAIL sqlite-probe: exit $status, $got"; fail=$((fail + 1)) ;;
esac

# The codebase database of S3 U2: build/dbtool (test/dbtool.c, src/db/).
# Row (1): the Poseidon2 permutation (BN254, width 3) of (0, 1, 2) equals the
# reference vector of
# https://raw.githubusercontent.com/HorizenLabs/poseidon2/main/plain_implementations/src/poseidon2/poseidon2.rs
dbrows=1
got=$(build/dbtool kat 2>&1) || got="exit $?: $got"
[ "$got" = "0bb61d24daca55eebcb1929a82650f328134334da98ea4f847f760054f4a3033
303b6f7c86d043bfcbcc80214f26a30277a15d3f74ca654992defe7ff8d03570
1ed25194542b12eef8617361c3ba7c52e660b145994427cc86296242cf766ec8" ] ||
  { echo "FAIL dbtool kat: got $got"; fail=$((fail + 1)); }
# Rows (2) and (3): build/dbtool hash prints one line for each definition
# (term hash, type hash, name). test/db/renamed.lang is test/db/base.lang with
# other binder names and comments: the same 3 lines. test/db/changed.lang
# changes one symbol of the last definition: lines 1 and 2 and the type hash
# and name of line 3 stay, the term hash of line 3 changes.
dbline() {
  printf '%s\n' "$1" | awk -v want="$2" 'NR <= 2 && want == "head" { print }
    NR == 3 && want == "term" { print $1 } NR == 3 && want == "rest" { print $2, $3 }'
}
hbase=$(build/dbtool hash test/db/base.lang 2>&1) || hbase="exit $?: $hbase"
hrenamed=$(build/dbtool hash test/db/renamed.lang 2>&1) || hrenamed="exit $?: $hrenamed"
hchanged=$(build/dbtool hash test/db/changed.lang 2>&1) || hchanged="exit $?: $hchanged"
dbrows=$((dbrows + 1))
[ "$(printf '%s\n' "$hbase" | rg -c '^[0-9a-f]{64} [0-9a-f]{64} [A-Za-z]+$')" = 3 ] && [ "$hbase" = "$hrenamed" ] ||
  { echo "FAIL dbtool hash renamed: want 3 equal lines, got $hbase / $hrenamed"; fail=$((fail + 1)); }
dbrows=$((dbrows + 1))
[ "$(dbline "$hbase" head)" = "$(dbline "$hchanged" head)" ] &&
  [ "$(dbline "$hbase" rest)" = "$(dbline "$hchanged" rest)" ] &&
  [ -n "$(dbline "$hchanged" term)" ] && [ "$(dbline "$hbase" term)" != "$(dbline "$hchanged" term)" ] ||
  { echo "FAIL dbtool hash changed: want only the term hash of line 3 changed, got $hchanged"; fail=$((fail + 1)); }
# Row (4): db_open sets foreign_keys 1, and an insert of a ref to a missing
# hash fails (ruling Q-S3-2).
dbrows=$((dbrows + 1))
got=$(build/dbtool fk "$tmp/u2.db" 2>&1) || got="exit $?: $got"
[ "$got" = "foreign_keys 1
fk refused" ] || { echo "FAIL dbtool fk: got $got"; fail=$((fail + 1)); }
# Row (5): langc export, then add of the export into a fresh db, gives the
# same sorted hash list and the same names rows (the S3 row test). The
# sqlite3 CLI reads both dbs; no sqlite3 CLI is a FAIL. test/db/base.lang
# gives 6 defs (3 terms, 3 types) and 3 names: 9 lines.
dbrows=$((dbrows + 1))
mkdir -p "$tmp/e5dir"
e5list() {
  sqlite3 "$1" "SELECT hex(hash) FROM defs ORDER BY 1; SELECT namespace, name, hex(hash) FROM names ORDER BY 1, 2"
}
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/e5a.db" add test/db/base.lang > "$tmp/e5.out" 2>&1 &&
  build/langc --db "$tmp/e5a.db" export "$tmp/e5dir" >> "$tmp/e5.out" 2>&1 &&
  build/langc --db "$tmp/e5b.db" add "$tmp/e5dir/program.lang" >> "$tmp/e5.out" 2>&1 &&
  e5a=$(e5list "$tmp/e5a.db") && e5b=$(e5list "$tmp/e5b.db") &&
  [ "$(printf '%s\n' "$e5a" | wc -l | tr -d ' ')" = 9 ] &&
  [ "$e5a" = "$e5b" ]; } ||
  { echo "FAIL langc export round trip: $(head -4 "$tmp/e5.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
# An output path that aliases the database must leave its bytes intact.
dbrows=$((dbrows + 1))
mkdir -p "$tmp/e5alias"
e5rc=0
{ ln "$tmp/e5a.db" "$tmp/e5alias/program.lang" &&
  cp "$tmp/e5a.db" "$tmp/e5before.db" &&
  { build/langc --db "$tmp/e5a.db" export "$tmp/e5alias" > "$tmp/e5alias.out" 2>&1 || e5rc=$?; } &&
  [ "$e5rc" = 1 ] && cmp -s "$tmp/e5a.db" "$tmp/e5before.db"; } ||
  { echo "FAIL langc export database alias: exit $e5rc"; fail=$((fail + 1)); }
# Rows (6) to (8b): the re-check repoint of ruling Q-S3-6. A changed
# definition gets a new hash, and langc add checks each dependent again with
# the new hash in one transaction. A fault rolls back all of it.
# rcpair ROW FIRST SECOND adds test/db/recheck-FIRST.lang to the fresh db
# $tmp/rcROW.db, then adds test/db/recheck-SECOND.lang. It prints one line:
# "rc N bytes SAME|DIFFER" (N is the exit status of the second add, the bytes
# compare the db before and after the second add), then the stdout of the
# second add.
rcpair() {
  rcpair_db="$tmp/rc$1.db"
  build/langc --db "$rcpair_db" add "test/db/recheck-$2.lang" > /dev/null 2>&1 ||
    { echo "first add exit $?"; return 0; }
  rcpair_before=$(shasum -a 256 "$rcpair_db" | cut -c1-64)
  rcpair_rc=0
  build/langc --db "$rcpair_db" add "test/db/recheck-$3.lang" > "$tmp/rc$1.o" 2> /dev/null || rcpair_rc=$?
  rcpair_after=$(shasum -a 256 "$rcpair_db" | cut -c1-64)
  rcpair_bytes=DIFFER
  [ "$rcpair_before" = "$rcpair_after" ] && rcpair_bytes=SAME
  echo "rc $rcpair_rc bytes $rcpair_bytes $(tr '\n' ' ' < "$tmp/rc$1.o")"
}
# Row (6): recheck-same.lang changes swap. The dependent bitBoth of
# recheck-sup.lang also uses bitId, which is not in the file: the fault
# "re-check: NAME_UNKNOWN", exit 1, and the db bytes do not change.
dbrows=$((dbrows + 1))
got=$(rcpair 6 sup same)
[ "$got" = 'rc 1 bytes SAME {"fault":"add","hash":"","name":"bitBoth","constraint":"re-check: NAME_UNKNOWN"} ' ] ||
  { echo "FAIL langc re-check unknown name: got $got"; fail=$((fail + 1)); }
# Row (7): recheck-same.lang changes swap of recheck-dep.lang. swap and its
# dependent twice get new hashes ("repointed":2), exit 0. An export, then an
# add of the export into a fresh db, gives the same 3 names rows.
dbrows=$((dbrows + 1))
mkdir -p "$tmp/rc7dir"
rcnames() {
  sqlite3 "$1" "SELECT namespace, name, hex(hash) FROM names ORDER BY 1, 2"
}
got=$(rcpair 7 dep same)
{ command -v sqlite3 > /dev/null 2>&1 &&
  [ "$got" = 'rc 0 bytes DIFFER {"defs":2,"types":0,"refs":3,"names":0,"repointed":2} ' ] &&
  build/langc --db "$tmp/rc7.db" export "$tmp/rc7dir" > "$tmp/rc7x.out" 2>&1 &&
  build/langc --db "$tmp/rc7b.db" add "$tmp/rc7dir/program.lang" >> "$tmp/rc7x.out" 2>&1 &&
  rc7a=$(rcnames "$tmp/rc7.db") && rc7b=$(rcnames "$tmp/rc7b.db") &&
  [ "$(printf '%s\n' "$rc7a" | wc -l | tr -d ' ')" = 3 ] &&
  [ "$rc7a" = "$rc7b" ]; } ||
  { echo "FAIL langc re-check repoint: got $got / $(head -4 "$tmp/rc7x.out" 2>&1 | tr '\n' ' ')"; fail=$((fail + 1)); }
# Row (8): recheck-newtype.lang gives swap a new type, and twice of
# recheck-dep.lang uses swap: the fault "new type repoint with dependents",
# exit 1, and the db bytes do not change.
dbrows=$((dbrows + 1))
got=$(rcpair 8 dep newtype)
case "$got" in
  'rc 1 bytes SAME {"fault":"add","hash":"'*'","name":"swap","constraint":"new type repoint with dependents"} ') ;;
  *) echo "FAIL langc re-check new type: got $got"; fail=$((fail + 1)) ;;
esac
# Row (8b): recheck-ty-break.lang changes Tw of recheck-ty.lang to Unit. The
# dependent tw then has the wrong binder type: the fault "re-check:
# TYPE_MISMATCH", exit 1, and the db bytes do not change.
dbrows=$((dbrows + 1))
got=$(rcpair 8b ty ty-break)
[ "$got" = 'rc 1 bytes SAME {"fault":"add","hash":"","name":"tw","constraint":"re-check: TYPE_MISMATCH"} ' ] ||
  { echo "FAIL langc re-check type mismatch: got $got"; fail=$((fail + 1)); }
# Row (9): langc rename (S3 U4, rulings Q-S3-11 and Q-S3-12). rename swap
# swapBits moves the name only: the names row of swap goes, a swapBits row
# at the same hash comes, the other names and all defs do not change, and
# one txlog row (verb rename) is added. Then each fault gives one JSON line,
# exit 1, and the db bytes do not change: no name, same name, bad name (a
# reserved name, not an identifier, a keyword) and name taken.
dbrows=$((dbrows + 1))
rnq() {
  sqlite3 "$tmp/rn.db" "$1" 2>&1
}
rnfault() {
  rnout=$(build/langc --db "$tmp/rn.db" rename "$1" "$2" 2>/dev/null) && rnstatus=0 || rnstatus=$?
  cmp -s "$tmp/rn.db" "$tmp/rn.keep" && rnbytes=SAME || rnbytes=DIFFER
  printf 'rc %s %s %s\n' "$rnstatus" "$rnbytes" "$rnout"
}
rnnames="SELECT namespace, name, hex(hash) FROM names WHERE name NOT IN ('swap', 'swapBits') ORDER BY 1, 2"
rndefs="SELECT hex(hash), kind, hex(tree), hex(type_hash) FROM defs ORDER BY 1"
rncounts='{"defs":0,"types":0,"refs":0,"names":1,"repointed":0}'
if command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/rn.db" add test/db/base.lang > /dev/null 2>&1; then
  rnswap=$(rnq "SELECT hex(hash) FROM names WHERE name = 'swap'")
  rnpick=$(rnq "SELECT lower(hex(hash)) FROM names WHERE name = 'pick'")
  rnn0=$(rnq "$rnnames")
  rnd0=$(rnq "$rndefs")
  rnt0=$(rnq "SELECT count(*) FROM txlog")
  rnmove=$(build/langc --db "$tmp/rn.db" rename swap swapBits 2>&1) && rnrc=0 || rnrc=$?
  rnmove="rc $rnrc $rnmove"
  rnlast=$(rnq "SELECT verb, names, repointed, new_hashes, counts FROM txlog ORDER BY id DESC LIMIT 1")
  { [ "$rnmove" = "rc 0 $rncounts" ] &&
    [ -n "$rnswap" ] &&
    [ "$(rnq "SELECT count(*) FROM names WHERE name = 'swap'")" = 0 ] &&
    [ "$(rnq "SELECT hex(hash) FROM names WHERE name = 'swapBits'")" = "$rnswap" ] &&
    [ "$(rnq "$rnnames")" = "$rnn0" ] &&
    [ "$(rnq "$rndefs")" = "$rnd0" ] &&
    [ "$(rnq "SELECT count(*) FROM txlog")" = "$((rnt0 + 1))" ] &&
    [ "$rnlast" = "rename|[\"swap\",\"swapBits\"]|[]|[]|$rncounts" ]; } ||
    { echo "FAIL langc rename: $rnmove / $rnlast"; fail=$((fail + 1)); }
  cp "$tmp/rn.db" "$tmp/rn.keep"
  rnf='{"fault":"rename","hash":"%s","name":"%s","constraint":"%s"}'
  want=$(printf "rc 1 SAME $rnf\n" "" nope "no name" "$rnpick" pick "same name" "$rnpick" Bool "bad name" "$rnpick" 9x "bad name" "$rnpick" def "bad name" "$rnpick" swapBits "name taken")
  got=$(rnfault nope x; rnfault pick pick; rnfault pick Bool; rnfault pick 9x; rnfault pick def; rnfault pick swapBits)
  [ -n "$rnpick" ] && [ "$got" = "$want" ] ||
    { echo "FAIL langc rename faults: got $got"; fail=$((fail + 1)); }
else
  echo "FAIL langc rename: no sqlite3 CLI or the add of base.lang failed"
  fail=$((fail + 1))
fi
# Row (10): langc query (S3 U4, design u4-design `## query`, ruling Q-S3-8
# (a)). On a fresh db of base.lang, the hashes in each line are the ones the
# sqlite3 CLI reads: name swap, hash swap (also in upper case), refs swap
# (Bit), dependents Bit (pick, swap), dependents swap (no line, exit 0),
# history swap. The faults no name, bad hash and no def give one JSON line
# and exit 1, a bad form gives exit 2, and the db bytes do not change. A
# missing db gives exit 2 and no file. After rename swap s2, history swap
# gives the add row and the rename row.
dbrows=$((dbrows + 1))
qyq() {
  sqlite3 "$tmp/qy.db" "$1" 2>&1
}
qyrun() {
  qyout=$(build/langc --db "$tmp/qy.db" query "$1" "$2" 2>/dev/null) && qystatus=0 || qystatus=$?
  printf 'rc %s %s\n' "$qystatus" "$qyout"
}
if command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/qy.db" add test/db/base.lang > /dev/null 2>&1; then
  cp "$tmp/qy.db" "$tmp/qy.keep"
  qyswap=$(qyq "SELECT lower(hex(hash)) FROM names WHERE name = 'swap'")
  qybit=$(qyq "SELECT lower(hex(hash)) FROM names WHERE name = 'Bit'")
  qypick=$(qyq "SELECT lower(hex(hash)) FROM names WHERE name = 'pick'")
  qytype=$(qyq "SELECT lower(hex(type_hash)) FROM defs WHERE lower(hex(hash)) = '$qyswap'")
  qyup=$(printf '%s' "$qyswap" | tr 'a-f' 'A-F')
  qyzero=0000000000000000000000000000000000000000000000000000000000000000
  qyadd='{"id":1,"verb":"add","names":["Bit","swap","pick"],"counts":{"defs":3,"types":3,"refs":2,"names":3,"repointed":0}}'
  qyren='{"id":2,"verb":"rename","names":["swap","s2"],"counts":{"defs":0,"types":0,"refs":0,"names":1,"repointed":0}}'
  qyf='{"fault":"query","hash":"%s","name":"%s","constraint":"%s"}'
  qydef="{\"hash\":\"$qyswap\",\"kind\":\"term\",\"type\":\"$qytype\",\"names\":[\"swap\"]}"
  want=$(printf '%s\n' \
    "rc 0 {\"name\":\"swap\",\"hash\":\"$qyswap\",\"kind\":\"term\"}" \
    "rc 0 $qydef" \
    "rc 0 $qydef" \
    "rc 0 {\"name\":\"Bit\",\"hash\":\"$qybit\"}" \
    "rc 0 {\"name\":\"pick\",\"hash\":\"$qypick\"}" \
    "{\"name\":\"swap\",\"hash\":\"$qyswap\"}" \
    "rc 0 " \
    "rc 0 $qyadd" \
    "rc 1 $(printf "$qyf" "" nope "no name")" \
    "rc 1 $(printf "$qyf" "" "" "bad hash")" \
    "rc 1 $(printf "$qyf" "$qyzero" "" "no def")" \
    "rc 2 ")
  got=$(qyrun name swap; qyrun hash "$qyswap"; qyrun hash "$qyup"; qyrun refs "$qyswap"; qyrun dependents "$qybit"; qyrun dependents "$qyswap"; qyrun history swap; qyrun name nope; qyrun hash zz; qyrun hash "$qyzero"; qyrun bogus x)
  qybytes=SAME
  cmp -s "$tmp/qy.db" "$tmp/qy.keep" || qybytes=DIFFER
  build/langc --db "$tmp/qy-missing.db" query name swap > /dev/null 2>&1 && qymiss=0 || qymiss=$?
  [ -e "$tmp/qy-missing.db" ] && qymade=MADE || qymade=none
  build/langc --db "$tmp/qy.db" rename swap s2 > /dev/null 2>&1 && qyrn=0 || qyrn=$?
  qyhist=$(qyrun history swap)
  { [ -n "$qyswap" ] && [ -n "$qybit" ] && [ -n "$qypick" ] && [ -n "$qytype" ] &&
    [ "$got" = "$want" ] && [ "$qybytes" = SAME ] &&
    [ "$qymiss" = 2 ] && [ "$qymade" = none ] && [ "$qyrn" = 0 ] &&
    [ "$qyhist" = "$(printf 'rc 0 %s\n%s' "$qyadd" "$qyren")" ]; } ||
    { echo "FAIL langc query: got $got / bytes $qybytes / missing rc $qymiss $qymade / rename rc $qyrn / $qyhist"; fail=$((fail + 1)); }
else
  echo "FAIL langc query: no sqlite3 CLI or the add of base.lang failed"
  fail=$((fail + 1))
fi

# Row (11): the busy fault (S3 U4, ruling Q-S3-9 (a)). build/dbtool hold
# keeps the RESERVED lock of a fresh db of base.lang for 3000 ms. The open
# of langc rename passes (it only reads), the BEGIN IMMEDIATE of rename waits
# DB_BUSY_MS, then rename gives the busy fault line and exit 1. The hold
# prints held and released and exits 0, and the names do not change.
dbrows=$((dbrows + 1))
bzq() {
  sqlite3 "$tmp/bz.db" "SELECT namespace, name, hex(hash) FROM names ORDER BY 1, 2" 2>&1
}
if command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/bz.db" add test/db/base.lang > /dev/null 2>&1; then
  bznames=$(bzq)
  build/dbtool hold "$tmp/bz.db" 3000 > "$tmp/bz.out" 2>&1 &
  bzpid=$!
  bzwait=0
  while [ "$bzwait" -lt 5 ] && ! rg -q -x -F held "$tmp/bz.out"; do
    sleep 1
    bzwait=$((bzwait + 1))
  done
  bzgot=$(build/langc --db "$tmp/bz.db" rename swap s2 2>/dev/null) && bzrc=0 || bzrc=$?
  wait "$bzpid" && bzhold=0 || bzhold=$?
  bzlog=$(tr '\n' ' ' < "$tmp/bz.out")
  bzafter=$(bzq)
  bzwant='{"fault":"rename","hash":"","name":"","constraint":"busy"}'
  bzsame=DIFFER
  [ "$bzafter" = "$bznames" ] && bzsame=SAME
  { [ -n "$bznames" ] && [ "$bzrc" = 1 ] && [ "$bzgot" = "$bzwant" ] &&
    [ "$bzhold" = 0 ] && [ "$bzlog" = "held released " ] && [ "$bzsame" = SAME ]; } ||
    { echo "FAIL langc rename busy: got rc $bzrc $bzgot / hold rc $bzhold $bzlog/ names $bzsame"; fail=$((fail + 1)); }
else
  echo "FAIL langc rename busy: no sqlite3 CLI or the add of base.lang failed"
  fail=$((fail + 1))
fi
# Row (12): the encoding version 1 pin (tree bytes + p2_hash, S3 U5, ruling
# Q-S3-14 (a)). build/dbtool hash test/db/base.lang equals the 3 pinned lines.
dbrows=$((dbrows + 1))
got=$(build/dbtool hash test/db/base.lang 2>&1) || got="exit $?: $got"
[ "$got" = "15fd6b386ca39170418280f0937e2180a2549f9572a6a23ef9c77b103861e741 18ee9e976c5edee79de5b4225007121bf1f8f13e64c0ad58d1e4ec2ae2686073 Bit
0b6d7d73b23018e6af960c849d25346685612ecfde335d5c757a2a39d62b7bad 2b517b76cf2b7f65323e88e49a8cf24f1d24e2a995df73edfb2bfa0d0e36d015 swap
0f327b5992235278489d26121640b03a19e7520c9f39efda5850f8b1db21e0bb 201ba382395799f3f7d668ebc5b138da02a506f6f062516f345e6185ef6d7f1c pick" ] ||
  { echo "FAIL dbtool hash pin: got $got"; fail=$((fail + 1)); }
# Row (13): ROLLBACK on a refused verb (S3 U5, kill row of m6a). dbtool tx
# runs one refused store_rename and one accepted store_rename on the same
# connection. Without ROLLBACK the second BEGIN IMMEDIATE fails.
dbrows=$((dbrows + 1))
if build/langc --db "$tmp/tx.db" add test/db/base.lang > /dev/null 2>&1; then
  got=$(build/dbtool tx "$tmp/tx.db" 2>&1) || got="exit $?: $got"
  [ "$got" = '{"fault":"rename","hash":"","name":"nosuch","constraint":"no name"}
tx refused rc 1
{"defs":0,"types":0,"refs":0,"names":1,"repointed":0}
tx after rc 0' ] ||
    { echo "FAIL dbtool tx: got $got"; fail=$((fail + 1)); }
else
  echo "FAIL dbtool tx: the add of base.lang failed"
  fail=$((fail + 1))
fi
# Row (14): export dependency order when ASCII name order reverses a term
# dependency (S3 U5, kill row of m7). alpha sorts before zeta and uses zeta.
# order.lang gives 3 defs (2 terms, 1 shared type) and 2 names: 5 lines.
dbrows=$((dbrows + 1))
mkdir -p "$tmp/o14dir"
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/o14a.db" add test/db/order.lang > "$tmp/o14.out" 2>&1 &&
  build/langc --db "$tmp/o14a.db" export "$tmp/o14dir" >> "$tmp/o14.out" 2>&1 &&
  build/langc --db "$tmp/o14b.db" add "$tmp/o14dir/program.lang" >> "$tmp/o14.out" 2>&1 &&
  o14a=$(e5list "$tmp/o14a.db") && o14b=$(e5list "$tmp/o14b.db") &&
  [ "$(printf '%s\n' "$o14a" | wc -l | tr -d ' ')" = 5 ] &&
  [ "$o14a" = "$o14b" ]; } ||
  { echo "FAIL langc export order: $(head -4 "$tmp/o14.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
# Row (15): export dependency order when the dependency is only in the type
# (S4 U2, Q-S4-6 ex_next fix). alpha sorts before zty; store_hash_def quotes
# types (unfolding globals), so this row writes a valid EX_DEF(zty) type tree
# into t15a.db to exercise ex_next on defs[j].type without moving S3 pins.
dbrows=$((dbrows + 1))
mkdir -p "$tmp/t15dir"
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/t15orig.db" add test/db/type-order.lang > "$tmp/t15.out" 2>&1 &&
  cp "$tmp/t15orig.db" "$tmp/t15a.db" &&
  t15z=$(sqlite3 "$tmp/t15a.db" "SELECT hex(hash) FROM names WHERE name = 'zty'") &&
  [ "${#t15z}" = 64 ] &&
  sqlite3 "$tmp/t15a.db" "INSERT INTO defs (hash, kind, tree, type_hash) VALUES (zeroblob(32), 'type', X'02${t15z}', NULL); UPDATE defs SET type_hash = zeroblob(32) WHERE hash = (SELECT hash FROM names WHERE name = 'alpha');" >> "$tmp/t15.out" 2>&1 &&
  build/langc --db "$tmp/t15a.db" export "$tmp/t15dir" >> "$tmp/t15.out" 2>&1 &&
  build/langc --db "$tmp/t15b.db" add "$tmp/t15dir/program.lang" >> "$tmp/t15.out" 2>&1 &&
  t15o=$(e5list "$tmp/t15orig.db") && t15b=$(e5list "$tmp/t15b.db") &&
  [ "$(printf '%s\n' "$t15o" | wc -l | tr -d ' ')" = 6 ] &&
  [ "$t15o" = "$t15b" ]; } ||
  { echo "FAIL langc export type order: $(head -4 "$tmp/t15.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
# Row (16): export round-trip with Bytes, SliceFits, and Fin (S4 U2c).
dbrows=$((dbrows + 1))
mkdir -p "$tmp/b16dir"
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/b16a.db" add test/db/bytes-order.lang > "$tmp/b16.out" 2>&1 &&
  build/langc --db "$tmp/b16a.db" export "$tmp/b16dir" >> "$tmp/b16.out" 2>&1 &&
  build/langc --db "$tmp/b16b.db" add "$tmp/b16dir/program.lang" >> "$tmp/b16.out" 2>&1 &&
  b16a=$(e5list "$tmp/b16a.db") && b16b=$(e5list "$tmp/b16b.db") &&
  [ "$(printf '%s\n' "$b16a" | wc -l | tr -d ' ')" = 12 ] &&
  [ "$b16a" = "$b16b" ]; } ||
  { echo "FAIL langc export bytes order: $(head -4 "$tmp/b16.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
# Row (17): export round-trip with BN254, Goldilocks, NonZero (F p), and 254-bit hex (S4 U2d).
dbrows=$((dbrows + 1))
mkdir -p "$tmp/f17dir"
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/f17a.db" add test/db/field-roundtrip.lang > "$tmp/f17.out" 2>&1 &&
  build/langc --db "$tmp/f17a.db" export "$tmp/f17dir" >> "$tmp/f17.out" 2>&1 &&
  build/langc --db "$tmp/f17b.db" add "$tmp/f17dir/program.lang" >> "$tmp/f17.out" 2>&1 &&
  f17a=$(e5list "$tmp/f17a.db") && f17b=$(e5list "$tmp/f17b.db") &&
  [ "$(printf '%s\n' "$f17a" | wc -l | tr -d ' ')" = 15 ] &&
  [ "$f17a" = "$f17b" ]; } ||
  { echo "FAIL langc export field roundtrip: $(head -4 "$tmp/f17.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
# Row (18): export round-trip with Record types, ops, and 64-hex Digest/Root literals (S4 U3).
dbrows=$((dbrows + 1))
mkdir -p "$tmp/r18dir"
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/r18a.db" add test/db/record-roundtrip.lang > "$tmp/r18.out" 2>&1 &&
  build/langc --db "$tmp/r18a.db" export "$tmp/r18dir" >> "$tmp/r18.out" 2>&1 &&
  build/langc --db "$tmp/r18b.db" add "$tmp/r18dir/program.lang" >> "$tmp/r18.out" 2>&1 &&
  r18a=$(e5list "$tmp/r18a.db") && r18b=$(e5list "$tmp/r18b.db") &&
  [ "$(printf '%s\n' "$r18a" | wc -l | tr -d ' ')" = 39 ] &&
  [ "$r18a" = "$r18b" ]; } ||
  { echo "FAIL langc export record roundtrip: $(head -4 "$tmp/r18.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
# Row (19): export round-trip with Words, Field, Record, and ZK (S4 U4).
dbrows=$((dbrows + 1))
mkdir -p "$tmp/z19dir"
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/z19a.db" add test/db/s4-full-roundtrip.lang > "$tmp/z19.out" 2>&1 &&
  build/langc --db "$tmp/z19a.db" export "$tmp/z19dir" >> "$tmp/z19.out" 2>&1 &&
  build/langc --db "$tmp/z19b.db" add "$tmp/z19dir/program.lang" >> "$tmp/z19.out" 2>&1 &&
  z19a=$(e5list "$tmp/z19a.db") && z19b=$(e5list "$tmp/z19b.db") &&
  [ "$(printf '%s\n' "$z19a" | wc -l | tr -d ' ')" = 79 ] &&
  [ "$z19a" = "$z19b" ]; } ||
  { echo "FAIL langc export s4 full roundtrip: $(head -4 "$tmp/z19.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
# Row (20): export round-trip with FHE and MPC types and ops (S7 U2).
dbrows=$((dbrows + 1))
mkdir -p "$tmp/s7dir"
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/s7a.db" add test/db/s7-roundtrip.lang > "$tmp/s7.out" 2>&1 &&
  build/langc --db "$tmp/s7a.db" export "$tmp/s7dir" >> "$tmp/s7.out" 2>&1 &&
  build/langc --db "$tmp/s7b.db" add "$tmp/s7dir/program.lang" >> "$tmp/s7.out" 2>&1 &&
  s7a=$(e5list "$tmp/s7a.db") && s7b=$(e5list "$tmp/s7b.db") &&
  [ "$(printf '%s\n' "$s7a" | wc -l | tr -d ' ')" = 65 ] &&
  [ "$s7a" = "$s7b" ]; } ||
  { echo "FAIL langc export s7 roundtrip: $(head -4 "$tmp/s7.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
# Row (21): export round-trip with Governance types and ops (S9 U2).
dbrows=$((dbrows + 1))
mkdir -p "$tmp/s9dir"
{ command -v sqlite3 > /dev/null 2>&1 &&
  build/langc --db "$tmp/s9a.db" add test/db/s9-roundtrip.lang > "$tmp/s9.out" 2>&1 &&
  build/langc --db "$tmp/s9a.db" export "$tmp/s9dir" >> "$tmp/s9.out" 2>&1 &&
  build/langc --db "$tmp/s9b.db" add "$tmp/s9dir/program.lang" >> "$tmp/s9.out" 2>&1 &&
  s9a=$(e5list "$tmp/s9a.db") && s9b=$(e5list "$tmp/s9b.db") &&
  [ "$(printf '%s\n' "$s9a" | wc -l | tr -d ' ')" = 55 ] &&
  [ "$s9a" = "$s9b" ]; } ||
  { echo "FAIL langc export s9 roundtrip: $(head -4 "$tmp/s9.out" | tr '\n' ' ')"; fail=$((fail + 1)); }
echo "db rows: $dbrows checked"

# S6 U2/U3/U4: shared CIR lowering, gadget witness, E-4 check, PLONKish and AIR JSON (--plonkish / --air).
cirlow=0
pkok=0
airok=0
status=0
rm -f "$tmp/bn254.json"
build/langc build examples/circuit-bn254.lang --plonkish "$tmp/bn254.json" 2>"$tmp/cir.err" || status=$?
satst=0
satgot=""
if [ "$status" -eq 0 ]; then
  satgot=$(build/sattool "$tmp/bn254.json" 2>&1) || satst=$?
fi
if [ "$status" -eq 0 ] && [ "$satst" -eq 0 ] && [ "$satgot" = "ok: 6 circuits, 6 witnesses" ]; then
  cirlow=$((cirlow + 1))
  pkok=6
else
  echo "FAIL circuit bn254: build=$status ($(head -n 1 "$tmp/cir.err")) sat=$satst ($satgot)"
  fail=$((fail + 1))
fi
status=0
rm -f "$tmp/goldilocks.json"
build/langc build examples/circuit-goldilocks.lang --air "$tmp/goldilocks.json" 2>"$tmp/cir.err" || status=$?
satst=0
satgot=""
if [ "$status" -eq 0 ]; then
  satgot=$(build/sattool "$tmp/goldilocks.json" 2>&1) || satst=$?
fi
if [ "$status" -eq 0 ] && [ "$satst" -eq 0 ] && [ "$satgot" = "ok: 6 circuits, 6 witnesses" ]; then
  cirlow=$((cirlow + 1))
  airok=6
else
  echo "FAIL circuit goldilocks: build=$status ($(head -n 1 "$tmp/cir.err")) sat=$satst ($satgot)"
  fail=$((fail + 1))
fi
echo "circuit lowerings: $cirlow lowered"

cirref=0
while read -r cfile cflag ccode; do
  status=0
  build/langc check "test/circuit-bad/$cfile" >/dev/null 2>&1 || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL circuit-bad check $cfile: exit $status"; fail=$((fail + 1)); }
  status=0
  rm -f "$tmp/cir-bad.out"
  build/langc build "test/circuit-bad/$cfile" "$cflag" "$tmp/cir-bad.out" 2>"$tmp/cir.err" || status=$?
  first=$(head -n 1 "$tmp/cir.err")
  cirref=$((cirref + 1))
  case "$status:$first" in
    "1:langc: $ccode: "*)
      [ ! -e "$tmp/cir-bad.out" ] || { echo "FAIL circuit-bad $cfile $cflag: wrote output on refusal"; fail=$((fail + 1)); } ;;
    *) echo "FAIL circuit-bad $cfile $cflag: want exit 1 and $ccode, got $status: $first"; fail=$((fail + 1)) ;;
  esac
done <test/circuit-bad/expect.txt
cir_usage() {
  cu_want="$1"
  shift
  status=0
  build/langc "$@" 2>"$tmp/cir.err" >/dev/null || status=$?
  first=$(head -n 1 "$tmp/cir.err")
  cirref=$((cirref + 1))
  case "$status:$first" in
    "2:langc: USAGE: -: $cu_want"*) ;;
    *) echo "FAIL circuit usage $*: want exit 2 and $cu_want, got $status: $first"; fail=$((fail + 1)) ;;
  esac
}
cir_usage "build flag '--plonkish' needs an output path" build examples/circuit-bn254.lang --plonkish
cir_usage "build flag '--air' needs an output path" build examples/circuit-goldilocks.lang --air
cir_usage "build flag '--plonkish' needs an output path" build examples/circuit-bn254.lang --plonkish --air "$tmp/cu.out"
cir_usage "--runtime is valid only with -o OUT" build examples/circuit-bn254.lang --plonkish "$tmp/cu.out" --runtime
cir_usage "build takes one target" build examples/circuit-bn254.lang --plonkish "$tmp/cu1.out" --air "$tmp/cu2.out"
echo "circuit refusals: $cirref checked"

# S6 U3: PLONKish JSON printer + build/sattool (BN254) + bad fixtures.
echo "plonkish: $pkok circuits, $pkok witnesses ok"
satbad=0
while read -r sfile scode; do
  satbad=$((satbad + 1))
  status=0
  got=$(build/sattool "test/satcheck/$sfile" 2>&1) || status=$?
  first=$(printf '%s\n' "$got" | head -n 1)
  if [ "$scode" = ok ]; then
    case "$status:$first" in
      "0:ok: "*) ;;
      *) echo "FAIL satcheck $sfile: want exit 0 and ok, got $status: $first"; fail=$((fail + 1)) ;;
    esac
  else
    case "$status:$first" in
      "1:sattool: $scode: "*) ;;
      *) echo "FAIL satcheck $sfile: want exit 1 and $scode, got $status: $first"; fail=$((fail + 1)) ;;
    esac
  fi
done <test/satcheck/expect.txt
status=0
got=$(build/sattool 2>&1) || status=$?
first=$(printf '%s\n' "$got" | head -n 1)
satbad=$((satbad + 1))
case "$status:$first" in
  "2:sattool: USAGE: "*) ;;
  *) echo "FAIL sattool usage: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
echo "sat bad rows: $satbad checked"

# S6 U4: Goldilocks AIR JSON printer + sattool AIR mode + bad fixtures + 16x2 guest circuit grid.
echo "air: $airok circuits, $airok witnesses ok"
airbad=0
while read -r afile acode; do
  airbad=$((airbad + 1))
  status=0
  got=$(build/sattool "test/aircheck/$afile" 2>&1) || status=$?
  first=$(printf '%s\n' "$got" | head -n 1)
  if [ "$acode" = ok ]; then
    case "$status:$first" in
      "0:ok: "*) ;;
      *) echo "FAIL aircheck $afile: want exit 0 and ok, got $status: $first"; fail=$((fail + 1)) ;;
    esac
  else
    case "$status:$first" in
      "1:sattool: $acode: "*) ;;
      *) echo "FAIL aircheck $afile: want exit 1 and $acode, got $status: $first"; fail=$((fail + 1)) ;;
    esac
  fi
done <test/aircheck/expect.txt
echo "air bad rows: $airbad checked"

gridfail=0
for gspec in "bn254:--plonkish" "goldilocks:--air"; do
  gfield=${gspec%%:*}
  gflag=${gspec#*:}
  gsrc="test/circuit-grid/grid-$gfield.lang"
  gout="$tmp/grid-$gfield.json"
  rm -f "$gout"
  status=0
  build/langc check "$gsrc" >/dev/null 2>"$tmp/cir.err" || status=$?
  if [ "$status" -ne 0 ]; then
    echo "FAIL circuit grid check $gsrc: exit $status ($(head -n 1 "$tmp/cir.err"))"
    fail=$((fail + 1))
    gridfail=$((gridfail + 1))
    continue
  fi
  status=0
  build/langc build "$gsrc" "$gflag" "$gout" 2>"$tmp/cir.err" || status=$?
  satst=0
  satgot=""
  if [ "$status" -eq 0 ]; then
    satgot=$(build/sattool "$gout" 2>&1) || satst=$?
  fi
  if [ "$status" -ne 0 ] || [ "$satst" -ne 0 ] || [ "$satgot" != "ok: 16 circuits, 16 witnesses" ]; then
    echo "FAIL circuit grid $gfield: build=$status ($(head -n 1 "$tmp/cir.err")) sat=$satst ($satgot)"
    fail=$((fail + 1))
    gridfail=$((gridfail + 1))
  fi
done
echo "circuit grid: 16 witnesses x 2 printers, $gridfail failures"

# S6 review fix: more public scalars than the base AIR trace has rows (4, or 32 with a ranged
# wire). The AIR trace grows to the next power of two that holds them. The shape pin proves it.
pubfail=0
for pspec in "bn254:--plonkish" "goldilocks:--air"; do
  pfield=${pspec%%:*}
  pflag=${pspec#*:}
  psrc="test/circuit-pub/pub-$pfield.lang"
  pout="$tmp/pub-$pfield.json"
  rm -f "$pout"
  status=0
  build/langc check "$psrc" >/dev/null 2>"$tmp/cir.err" || status=$?
  if [ "$status" -eq 0 ]; then
    build/langc build "$psrc" "$pflag" "$pout" 2>"$tmp/cir.err" || status=$?
  fi
  satst=0
  satgot=""
  if [ "$status" -eq 0 ]; then
    satgot=$(build/sattool "$pout" 2>&1) || satst=$?
  fi
  if [ "$status" -ne 0 ] || [ "$satst" -ne 0 ] || [ "$satgot" != "ok: 2 circuits, 2 witnesses" ]; then
    echo "FAIL circuit pub $pfield: build=$status ($(head -n 1 "$tmp/cir.err")) sat=$satst ($satgot)"
    fail=$((fail + 1))
    pubfail=$((pubfail + 1))
  fi
done
pubshape=""
if [ -f "$tmp/pub-goldilocks.json" ]; then
  pubshape=$(rg -o '"k":[0-9]+,"rows":[0-9]+|"public":[0-9]+' "$tmp/pub-goldilocks.json" | tr '\n' ' ')
fi
if [ "$pubshape" != '"k":3,"rows":8 "public":5 "k":6,"rows":64 "public":33 ' ]; then
  echo "FAIL circuit pub AIR shape: got ${pubshape:-missing}"
  fail=$((fail + 1))
  pubfail=$((pubfail + 1))
fi
echo "circuit pub: 2 witnesses x 2 printers, $pubfail failures"

# S6 U5: deterministic JSON output pins (bn254, goldilocks, grid-bn254, grid-goldilocks).
cbmis=0
for cbspec in \
  "bn254.json:fce6d90b6d1bb0043b019be4abbe23fb96a501de8bdcb3cc2c7fe5f694c280df" \
  "goldilocks.json:368d74ce82b34a635eb94a5c24ce40da9cfe6fc6b0a209aa81fdd4251c56cf69" \
  "grid-bn254.json:f115512a4599ed47b344ef4bf717620fd3b3543f6154f55326fc1a86eab94a72" \
  "grid-goldilocks.json:f027baee61c78a98b38ae3af782cab0d38b098d3834c6b20aeff4d5421aa8c46"
do
  cbfile=${cbspec%%:*}
  cbwant=${cbspec#*:}
  cbgot=""
  if [ -f "$tmp/$cbfile" ]; then
    cbgot=$(shasum -a 256 "$tmp/$cbfile" | cut -c1-64)
  fi
  if [ "$cbgot" != "$cbwant" ]; then
    echo "FAIL circuit bytes $cbfile: want $cbwant, got ${cbgot:-missing}"
    fail=$((fail + 1))
    cbmis=$((cbmis + 1))
  fi
done
echo "circuit bytes: 4 outputs pinned, $cbmis mismatches"

# S6 U5: in-process E-4 negative witness rows (cir_check must refuse with CIRCUIT_UNSAT).
status=0
got=$(build/cirtool 2>&1) || status=$?
okrows=$(printf '%s\n' "$got" | rg -c '^ok ' || echo 0)
last=$(printf '%s\n' "$got" | tail -n 1)
if [ "$status" -ne 0 ] || [ "$okrows" -ne 8 ] || [ "$last" != "cir unsat rows: 8 checked" ]; then
  echo "FAIL cirtool: exit $status, ok=$okrows ($last)"
  fail=$((fail + 1))
fi
echo "cir unsat rows: $okrows checked"

# S7 U3: FHE op graph IR, E-5 noise check, notary-fhe v1 JSON (--fhe), build/fhetool, bad fixtures, and guest grid.
fhelow=0
fhegraphs=0
fheevals=0
status=0
rm -f "$tmp/fhe-graph.json"
build/langc build examples/fhe-graph.lang --fhe "$tmp/fhe-graph.json" 2>"$tmp/fhe.err" || status=$?
fhest=0
fhegot=""
if [ "$status" -eq 0 ]; then
  fhegot=$(build/fhetool "$tmp/fhe-graph.json" 2>&1) || fhest=$?
fi
if [ "$status" -eq 0 ] && [ "$fhest" -eq 0 ] && [ "$fhegot" = "ok: 13 graphs, 111 plain evals" ]; then
  fhelow=$((fhelow + 1))
  fhegraphs=13
  fheevals=111
else
  echo "FAIL fhe-graph: build=$status ($(head -n 1 "$tmp/fhe.err")) fhetool=$fhest ($fhegot)"
  fail=$((fail + 1))
fi
echo "fhe lowerings: $fhelow lowered"

fheref=0
while read -r ffile fcode; do
  status=0
  build/langc check "test/fhe-bad/$ffile" >/dev/null 2>&1 || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL fhe-bad check $ffile: exit $status"; fail=$((fail + 1)); }
  status=0
  rm -f "$tmp/fhe-bad.out"
  build/langc build "test/fhe-bad/$ffile" --fhe "$tmp/fhe-bad.out" 2>"$tmp/fhe.err" || status=$?
  first=$(head -n 1 "$tmp/fhe.err")
  fheref=$((fheref + 1))
  case "$status:$first" in
    "1:langc: $fcode: "*)
      [ ! -e "$tmp/fhe-bad.out" ] || { echo "FAIL fhe-bad $ffile: wrote output on refusal"; fail=$((fail + 1)); } ;;
    *) echo "FAIL fhe-bad $ffile: want exit 1 and $fcode, got $status: $first"; fail=$((fail + 1)) ;;
  esac
done <test/fhe-bad/expect.txt
fhe_usage() {
  fu_want="$1"
  shift
  status=0
  build/langc "$@" 2>"$tmp/fhe.err" >/dev/null || status=$?
  first=$(head -n 1 "$tmp/fhe.err")
  fheref=$((fheref + 1))
  case "$status:$first" in
    "2:langc: USAGE: -: $fu_want"*) ;;
    *) echo "FAIL fhe usage $*: want exit 2 and $fu_want, got $status: $first"; fail=$((fail + 1)) ;;
  esac
}
fhe_usage "build flag '--fhe' needs an output path" build examples/fhe-graph.lang --fhe
fhe_usage "build flag '--fhe' needs an output path" build examples/fhe-graph.lang --fhe --air "$tmp/fu.out"
fhe_usage "--runtime is valid only with -o OUT" build examples/fhe-graph.lang --fhe "$tmp/fu.out" --runtime
fhe_usage "build takes one target" build examples/fhe-graph.lang --fhe "$tmp/fu1.out" --plonkish "$tmp/fu2.out"
echo "fhe refusals: $fheref checked"

echo "fhe graphs: $fhegraphs graphs, $fheevals plain evals ok"
fhebad=0
while read -r fbfile fbcode; do
  fhebad=$((fhebad + 1))
  status=0
  got=$(build/fhetool "test/fhecheck/$fbfile" 2>&1) || status=$?
  first=$(printf '%s\n' "$got" | head -n 1)
  if [ "$fbcode" = ok ]; then
    case "$status:$first" in
      "0:ok: "*) ;;
      *) echo "FAIL fhecheck $fbfile: want exit 0 and ok, got $status: $first"; fail=$((fail + 1)) ;;
    esac
  else
    case "$status:$first" in
      "1:fhetool: $fbcode: "*) ;;
      *) echo "FAIL fhecheck $fbfile: want exit 1 and $fbcode, got $status: $first"; fail=$((fail + 1)) ;;
    esac
  fi
done <test/fhecheck/expect.txt
status=0
got=$(build/fhetool 2>&1) || status=$?
first=$(printf '%s\n' "$got" | head -n 1)
fhebad=$((fhebad + 1))
case "$status:$first" in
  "2:fhetool: USAGE: "*) ;;
  *) echo "FAIL fhetool usage: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
fhetool_usage() {
  status=0
  got=$(build/fhetool "$@" 2>&1) || status=$?
  first=$(printf '%s\n' "$got" | head -n 1)
  fhebad=$((fhebad + 1))
  case "$status:$first" in
    "2:fhetool: USAGE: "*) ;;
    *) echo "FAIL fhetool usage $*: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
  esac
}
fhetool_usage test/fhecheck/ok-gates.json --eval no_such_graph 00
fhetool_usage test/fhecheck/ok-gates.json --eval nand_boot 0
fhetool_usage test/fhecheck/ok-gates.json --eval nand_boot 02
echo "fhe bad rows: $fhebad checked"

fhegrid=0
fhegridmis=0
while read -r fgdef fggraph fgbits; do
  fhegrid=$((fhegrid + 1))
  status=0
  fgev=$(build/langc eval examples/fhe-graph.lang "$fgdef" 2>"$tmp/fhe.err") || status=$?
  fgbit=""
  if [ "$status" -eq 0 ]; then
    case "$fgev" in
      true) fgbit=1 ;;
      false) fgbit=0 ;;
      *) fgbit="bad:$fgev" ;;
    esac
  else
    fgbit="eval-exit-$status"
  fi
  fhest=0
  fgft=""
  if [ -f "$tmp/fhe-graph.json" ]; then
    fgft=$(build/fhetool "$tmp/fhe-graph.json" --eval "$fggraph" "$fgbits" 2>&1) || fhest=$?
  else
    fhest=1
    fgft="missing-json"
  fi
  if [ "$status" -ne 0 ] || [ "$fhest" -ne 0 ] || [ "$fgbit" != "$fgft" ]; then
    echo "FAIL fhe grid $fgdef ($fggraph $fgbits): eval=$fgbit fhetool=$fhest:$fgft"
    fail=$((fail + 1))
    fhegridmis=$((fhegridmis + 1))
  fi
done <test/fhe-grid/cases.txt
echo "fhe grid: $fhegrid cases, $fhegridmis mismatches"

# S7 U4: MPC circuit IR (plain SPDZ + Bristol Fashion), E-6 MAC check, notary-mpc v1 JSON (--mpc), build/mpctool, bad fixtures, and 2-field guest grid.
mpclow=0
mpccircs=0
mpcevals=0
status=0
rm -f "$tmp/mpc-circuit.json"
build/langc build examples/mpc-circuit.lang --mpc "$tmp/mpc-circuit.json" 2>"$tmp/mpc.err" || status=$?
mpcst=0
mpcgot=""
if [ "$status" -eq 0 ]; then
  mpcgot=$(build/mpctool "$tmp/mpc-circuit.json" 2>&1) || mpcst=$?
fi
if [ "$status" -eq 0 ] && [ "$mpcst" -eq 0 ] && [ "$mpcgot" = "ok: 32 circuits, 288 plain evals" ]; then
  mpclow=$((mpclow + 1))
  mpccircs=32
  mpcevals=288
else
  echo "FAIL mpc-circuit: build=$status ($(head -n 1 "$tmp/mpc.err")) mpctool=$mpcst ($mpcgot)"
  fail=$((fail + 1))
fi
echo "mpc lowerings: $mpclow lowered"

mpcref=0
while read -r mfile mcode; do
  status=0
  build/langc check "test/mpc-bad/$mfile" >/dev/null 2>&1 || status=$?
  [ "$status" -eq 0 ] || { echo "FAIL mpc-bad check $mfile: exit $status"; fail=$((fail + 1)); }
  status=0
  rm -f "$tmp/mpc-bad.out"
  build/langc build "test/mpc-bad/$mfile" --mpc "$tmp/mpc-bad.out" 2>"$tmp/mpc.err" || status=$?
  first=$(head -n 1 "$tmp/mpc.err")
  mpcref=$((mpcref + 1))
  case "$status:$first" in
    "1:langc: $mcode: "*)
      [ ! -e "$tmp/mpc-bad.out" ] || { echo "FAIL mpc-bad $mfile: wrote output on refusal"; fail=$((fail + 1)); } ;;
    *) echo "FAIL mpc-bad $mfile: want exit 1 and $mcode, got $status: $first"; fail=$((fail + 1)) ;;
  esac
done <test/mpc-bad/expect.txt
mpc_usage() {
  mu_want="$1"
  shift
  status=0
  build/langc "$@" 2>"$tmp/mpc.err" >/dev/null || status=$?
  first=$(head -n 1 "$tmp/mpc.err")
  mpcref=$((mpcref + 1))
  case "$status:$first" in
    "2:langc: USAGE: -: $mu_want"*) ;;
    *) echo "FAIL mpc usage $*: want exit 2 and $mu_want, got $status: $first"; fail=$((fail + 1)) ;;
  esac
}
mpc_usage "build flag '--mpc' needs an output path" build examples/mpc-circuit.lang --mpc
mpc_usage "build flag '--mpc' needs an output path" build examples/mpc-circuit.lang --mpc --fhe "$tmp/mu.out"
mpc_usage "--runtime is valid only with -o OUT" build examples/mpc-circuit.lang --mpc "$tmp/mu.out" --runtime
mpc_usage "build takes one target" build examples/mpc-circuit.lang --mpc "$tmp/mu1.out" --fhe "$tmp/mu2.out"
echo "mpc refusals: $mpcref checked"

echo "mpc circuits: $mpccircs circuits, $mpcevals plain evals ok"
mpcbad=0
while read -r mbfile mbcode; do
  mpcbad=$((mpcbad + 1))
  status=0
  got=$(build/mpctool "test/mpccheck/$mbfile" 2>&1) || status=$?
  first=$(printf '%s\n' "$got" | head -n 1)
  if [ "$mbcode" = ok ]; then
    case "$status:$first" in
      "0:ok: "*) ;;
      *) echo "FAIL mpccheck $mbfile: want exit 0 and ok, got $status: $first"; fail=$((fail + 1)) ;;
    esac
  else
    case "$status:$first" in
      "1:mpctool: $mbcode: "*) ;;
      *) echo "FAIL mpccheck $mbfile: want exit 1 and $mbcode, got $status: $first"; fail=$((fail + 1)) ;;
    esac
  fi
done <test/mpccheck/expect.txt
status=0
got=$(build/mpctool 2>&1) || status=$?
first=$(printf '%s\n' "$got" | head -n 1)
mpcbad=$((mpcbad + 1))
case "$status:$first" in
  "2:mpctool: USAGE: "*) ;;
  *) echo "FAIL mpctool usage: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
mpctool_usage() {
  status=0
  got=$(build/mpctool "$@" 2>&1) || status=$?
  first=$(printf '%s\n' "$got" | head -n 1)
  mpcbad=$((mpcbad + 1))
  case "$status:$first" in
    "2:mpctool: USAGE: "*) ;;
    *) echo "FAIL mpctool usage $*: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
  esac
}
mpctool_usage test/mpccheck/ok-bn-linear.json --eval no_such_circuit 0
mpctool_usage test/mpccheck/ok-bn-linear.json --eval bn_lin 1
mpctool_usage test/mpccheck/ok-bn-linear.json --eval bn_lin 00
echo "mpc bad rows: $mpcbad checked"

mpcgrid=0
mpcgridmis=0
while read -r mbndef mbncirc mgldef mglcirc mrow; do
  mpcgrid=$((mpcgrid + 1))
  for mfpair in "bn|$mbndef|$mbncirc" "gl|$mgldef|$mglcirc"; do
    mftag=${mfpair%%|*}
    mfrest=${mfpair#*|}
    mfdef=${mfrest%%|*}
    mfcirc=${mfrest#*|}
    status=0
    mfev=$(build/langc eval examples/mpc-circuit.lang "$mfdef" 2>"$tmp/mpc.err") || status=$?
    mpcst=0
    mfmt=""
    if [ -f "$tmp/mpc-circuit.json" ]; then
      mfmt=$(build/mpctool "$tmp/mpc-circuit.json" --eval "$mfcirc" "$mrow" 2>&1) || mpcst=$?
    else
      mpcst=1
      mfmt="missing-json"
    fi
    if [ "$status" -ne 0 ] || [ "$mpcst" -ne 0 ] || [ "$mfev" != "$mfmt" ]; then
      echo "FAIL mpc grid $mftag $mfdef ($mfcirc $mrow): eval=$status:$mfev mpctool=$mpcst:$mfmt"
      fail=$((fail + 1))
      mpcgridmis=$((mpcgridmis + 1))
    fi
  done
done <test/mpc-grid/cases.txt
echo "mpc grid: $mpcgrid cases x 2 fields, $mpcgridmis mismatches"

# S7 U5: deterministic JSON byte pins (fhe-graph, mpc-circuit) and in-process E-5 / E-6 tamper rows.
s7mis=0
for s7spec in \
  "fhe-graph.json:examples/fhe-graph.lang:--fhe:e927a21c20af260ba71728fe651d7913f6577186bffc15d5ed022c5b89a4fe93" \
  "mpc-circuit.json:examples/mpc-circuit.lang:--mpc:6e0f6fe5d42ec7e2d07813de41e68f82f9adbb2a855658f58649193101c58570"
do
  s7file=${s7spec%%:*}
  s7rest=${s7spec#*:}
  s7src=${s7rest%%:*}
  s7rest=${s7rest#*:}
  s7flag=${s7rest%%:*}
  s7want=${s7rest#*:}
  s7out2="$tmp/${s7file%.json}-2.json"
  rm -f "$s7out2"
  status=0
  build/langc build "$s7src" "$s7flag" "$s7out2" 2>"$tmp/s7b.err" || status=$?
  s7got=""
  if [ -f "$tmp/$s7file" ]; then
    s7got=$(shasum -a 256 "$tmp/$s7file" | cut -c1-64)
  fi
  if [ "$status" -ne 0 ] || [ ! -f "$tmp/$s7file" ] || [ ! -f "$s7out2" ] || ! cmp -s "$tmp/$s7file" "$s7out2" || [ "$s7got" != "$s7want" ]; then
    echo "FAIL s7 bytes $s7file: build2=$status want $s7want, got ${s7got:-missing}"
    fail=$((fail + 1))
    s7mis=$((s7mis + 1))
  fi
done
echo "s7 bytes: 2 outputs pinned, $s7mis mismatches"

status=0
got=$(build/s7checktool 2>&1) || status=$?
okrows=$(printf '%s\n' "$got" | rg -c '^ok ' || echo 0)
last=$(printf '%s\n' "$got" | tail -n 1)
if [ "$status" -ne 0 ] || [ "$okrows" -ne 44 ] || [ "$last" != "s7 check rows: 44 checked" ]; then
  echo "FAIL s7checktool: exit $status, ok=$okrows ($last)"
  fail=$((fail + 1))
fi
echo "s7 check rows: $okrows checked"

# S8 U2: SP1 v6.3.1 RV64IM ELF64 emission on the 44 grid modules and refusals.
rvmods=0
for rv_f in examples/*.lang test/ir/natops.lang test/ir/block.lang test/ir/proof-trap.lang; do
  rv_base=$(basename "$rv_f" .lang)
  rv_elf="$tmp/$rv_base.elf"
  rm -f "$rv_elf"
  if ! build/langc $(difkit "$rv_f") build "$rv_f" --riscv "$rv_elf" 2>"$tmp/rv.err"; then
    echo "FAIL riscv emit $rv_f: $(head -n 1 "$tmp/rv.err")"
    fail=$((fail + 1))
    continue
  fi
  rv_hdr=$(od -v -A n -t x1 -N 7 "$rv_elf" | tr -s ' \n' ' ' | awk '{$1=$1; print}')
  if [ ! -s "$rv_elf" ] || [ "$rv_hdr" != "7f 45 4c 46 02 01 01" ]; then
    echo "FAIL riscv header $rv_f: size/magic got '$rv_hdr'"
    fail=$((fail + 1))
    continue
  fi
  rvmods=$((rvmods + 1))
done
echo "riscv emit: $rvmods modules"

rvrefusals=0
rv_refuse_lower() {
  rv_rf="$1"
  rv_rw="$2"
  rv_ro="$tmp/rv-refuse.elf"
  rm -f "$rv_ro"
  status=0
  build/langc --kit build "$rv_rf" --riscv "$rv_ro" 2>"$tmp/rv.err" || status=$?
  first=$(head -n 1 "$tmp/rv.err")
  case "$status:$first" in
    "1:langc: $rv_rw"*)
      [ ! -e "$rv_ro" ] || { echo "FAIL riscv refusal $rv_rf: writer created output file"; fail=$((fail + 1)); } ;;
    *) echo "FAIL riscv refusal $rv_rf: want exit 1 and $rv_rw, got $status: $first"; fail=$((fail + 1)) ;;
  esac
  rvrefusals=$((rvrefusals + 1))
}
rv_refuse_lower test/ir/s4-op.lang "REFUSE_LOWER: useBool: "
rv_refuse_lower test/ir/fhe.lang "REFUSE_LOWER: fheEntry: the Wasm host does not lower an FHE operation"
rv_refuse_lower test/ir/mpc.lang "REFUSE_LOWER: mpcEntry: the Wasm host does not lower an MPC operation"

status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --riscv 2>"$tmp/rv.err" || status=$?
first=$(head -n 1 "$tmp/rv.err")
case "$status:$first" in
  "2:langc: USAGE: -: build flag '--riscv' needs an output path"*) ;;
  *) echo "FAIL usage build --riscv no path: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
rvrefusals=$((rvrefusals + 1))

rm -f "$tmp/rv-a.elf" "$tmp/rv-b.c"
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --riscv "$tmp/rv-a.elf" --c99 "$tmp/rv-b.c" 2>"$tmp/rv.err" || status=$?
first=$(head -n 1 "$tmp/rv.err")
case "$status:$first" in
  "2:langc: USAGE: -: build takes one target"*)
    [ ! -e "$tmp/rv-a.elf" ] && [ ! -e "$tmp/rv-b.c" ] || { echo "FAIL usage build --riscv --c99: created output file"; fail=$((fail + 1)); } ;;
  *) echo "FAIL usage build --riscv --c99: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
rvrefusals=$((rvrefusals + 1))

rm -f "$tmp/rv-a.wasm" "$tmp/rv-b.elf"
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang -o "$tmp/rv-a.wasm" --riscv "$tmp/rv-b.elf" 2>"$tmp/rv.err" || status=$?
first=$(head -n 1 "$tmp/rv.err")
case "$status:$first" in
  "2:langc: USAGE: -: build takes one target"*)
    [ ! -e "$tmp/rv-a.wasm" ] && [ ! -e "$tmp/rv-b.elf" ] || { echo "FAIL usage build -o --riscv: created output file"; fail=$((fail + 1)); } ;;
  *) echo "FAIL usage build -o --riscv: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
rvrefusals=$((rvrefusals + 1))

rm -f "$tmp/rv-rt.elf"
status=0
build/langc $(kit examples/kit.txt functions.lang) build examples/functions.lang --riscv "$tmp/rv-rt.elf" --runtime 2>"$tmp/rv.err" || status=$?
first=$(head -n 1 "$tmp/rv.err")
case "$status:$first" in
  "2:langc: USAGE: -: --runtime is valid only with -o OUT"*)
    [ ! -e "$tmp/rv-rt.elf" ] || { echo "FAIL usage build --riscv --runtime: created output file"; fail=$((fail + 1)); } ;;
  *) echo "FAIL usage build --riscv --runtime: want exit 2 and USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
rvrefusals=$((rvrefusals + 1))
echo "riscv refusals: $rvrefusals checked"

# S8 U4: deterministic ELF64 byte pins, bad rows (test/rvcheck/expect.txt + USAGE), and rvchecktool.
rvmis=0
for rvspec in \
  "natops.elf:test/ir/natops.lang:15f856fc270d2c4511091f0cc3053752edd077a8fde8b333f19a27f45efdf4bc" \
  "algebra.elf:examples/algebra.lang:53d09200bf9e206cfcf0b06041921c5f0fca6062a602a8f2e64909d4f9e8a669"
do
  rvfile=${rvspec%%:*}
  rvrest=${rvspec#*:}
  rvsrc=${rvrest%%:*}
  rvwant=${rvrest#*:}
  rvout2="$tmp/${rvfile%.elf}-2.elf"
  rm -f "$rvout2"
  status=0
  build/langc $(difkit "$rvsrc") build "$rvsrc" --riscv "$rvout2" 2>"$tmp/rvb.err" || status=$?
  rvgot=""
  if [ -f "$tmp/$rvfile" ]; then
    rvgot=$(shasum -a 256 "$tmp/$rvfile" | cut -c1-64)
  fi
  if [ "$status" -ne 0 ] || [ ! -f "$tmp/$rvfile" ] || [ ! -f "$rvout2" ] || ! cmp -s "$tmp/$rvfile" "$rvout2" || [ "$rvgot" != "$rvwant" ]; then
    echo "FAIL riscv bytes $rvfile: build2=$status want $rvwant, got ${rvgot:-missing}"
    fail=$((fail + 1))
    rvmis=$((rvmis + 1))
  fi
done
echo "riscv bytes: 2 outputs pinned, $rvmis mismatches"

rvbad=0
while read -r rv_name rv_off rv_oct rv_mode rv_want rv_arg; do
  cp "$tmp/natops.elf" "$tmp/rv-mut.elf"
  printf "$rv_oct" | dd of="$tmp/rv-mut.elf" bs=1 seek="$rv_off" conv=notrunc 2>/dev/null
  status=0
  if [ -n "$rv_arg" ]; then
    build/rvtool "$tmp/rv-mut.elf" "--$rv_mode" "$rv_arg" >"$tmp/rvm.out" 2>"$tmp/rvm.err" || status=$?
  else
    build/rvtool "$tmp/rv-mut.elf" "--$rv_mode" >"$tmp/rvm.out" 2>"$tmp/rvm.err" || status=$?
  fi
  first=$(head -n 1 "$tmp/rvm.err")
  case "$status:$first" in
    "1:rvtool: $rv_want: "*) ;;
    *) echo "FAIL riscv bad $rv_name: want exit 1 $rv_want, got $status: $first"; fail=$((fail + 1)) ;;
  esac
  rvbad=$((rvbad + 1))
done <test/rvcheck/expect.txt

rv_bad_check() {
  rv_blabel="$1"
  rv_bwant_rc="$2"
  rv_bwant_code="$3"
  shift 3
  status=0
  "$@" >"$tmp/rvm.out" 2>"$tmp/rvm.err" || status=$?
  first=$(head -n 1 "$tmp/rvm.err")
  case "$status:$first" in
    "$rv_bwant_rc:rvtool: $rv_bwant_code: "*) ;;
    *) echo "FAIL riscv bad $rv_blabel: want exit $rv_bwant_rc $rv_bwant_code, got $status: $first"; fail=$((fail + 1)) ;;
  esac
  rvbad=$((rvbad + 1))
}

printf 'short' >"$tmp/rv-short.elf"
rv_bad_check short-file 1 RV_ELF build/rvtool "$tmp/rv-short.elf" --check
rv_bad_check non-elf 1 RV_ELF build/rvtool test/rvtool.c --check
rv_bad_check usage-no-mode 2 USAGE build/rvtool "$tmp/natops.elf"
rv_bad_check usage-bad-hex 2 USAGE build/rvtool "$tmp/natops.elf" --raw-hint 0g
rv_bad_check usage-odd-hex 2 USAGE build/rvtool "$tmp/natops.elf" --raw-hint 0
rv_bad_check usage-missing-file 2 USAGE build/rvtool "$tmp/no-such-rv-file.elf" --check

printf 'nosuch 1\n' >"$tmp/rv-bad-in.txt"
status=0
build/rvtool "$tmp/natops.elf" --run <"$tmp/rv-bad-in.txt" >"$tmp/rvm.out" 2>"$tmp/rvm.err" || status=$?
first=$(head -n 1 "$tmp/rvm.err")
case "$status:$first" in
  "2:rvtool: USAGE: "*) ;;
  *) echo "FAIL riscv bad usage-unknown-entry: want exit 2 USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
rvbad=$((rvbad + 1))

printf 'addOr abc\n' >"$tmp/rv-bad-in.txt"
status=0
build/rvtool "$tmp/natops.elf" --run <"$tmp/rv-bad-in.txt" >"$tmp/rvm.out" 2>"$tmp/rvm.err" || status=$?
first=$(head -n 1 "$tmp/rvm.err")
case "$status:$first" in
  "2:rvtool: USAGE: "*) ;;
  *) echo "FAIL riscv bad usage-bad-arg: want exit 2 USAGE, got $status: $first"; fail=$((fail + 1)) ;;
esac
rvbad=$((rvbad + 1))

if [ "$rvbad" -ne 71 ]; then
  echo "FAIL riscv bad rows: expected 71, got $rvbad"
  fail=$((fail + 1))
fi
echo "riscv bad rows: $rvbad checked"

status=0
got=$(build/rvchecktool 2>&1) || status=$?
rvokrows=$(printf '%s\n' "$got" | rg -c '^ok ' || echo 0)
last=$(printf '%s\n' "$got" | tail -n 1)
if [ "$status" -ne 0 ] || [ "$rvokrows" -ne 28 ] || [ "$last" != "riscv check rows: 28 checked" ]; then
  echo "FAIL rvchecktool: exit $status, ok=$rvokrows ($last)"
  fail=$((fail + 1))
fi
echo "riscv check rows: $rvokrows checked"

if ! NOTARY_RV_TEST_DIR="$tmp" build/rvchecktool --cli; then
  fail=$((fail + 1))
fi

status=0
got=$(build/govchecktool 2>&1) || status=$?
govokrows=$(printf '%s\n' "$got" | rg -c '^ok ' || echo 0)
last=$(printf '%s\n' "$got" | tail -n 1)
if [ "$status" -ne 0 ] || [ "$govokrows" -ne 60 ] || [ "$last" != "gov model: 60 checks" ]; then
  echo "FAIL govchecktool: exit $status, ok=$govokrows ($last)"
  fail=$((fail + 1))
fi
echo "gov model: $govokrows checks"

# S9 U3: governance CLI rows (emit + sattool, bit-exact repeat, amend, refusals).
# Each run uses pop 4, gens 2, max_tok 8 on the 6924-byte fixture model.
govm=test/gov/fixture.nmod
govs=test/gov/fixture.scorer

govemit=0
govrepeat=0
gov_emit() {
  # $1 = guest stem, $2.. = the govProve entry names in file order (3 lines for each bundle).
  gestem=$1
  shift
  status=0
  build/langc --model "$govm" --scorer "$govs" build "test/gov/$gestem.lang" --gov "$tmp/gov-$gestem.json" >/dev/null 2>"$tmp/gov-$gestem.err" || status=$?
  if [ "$status" -ne 0 ] || [ ! -f "$tmp/gov-$gestem.json" ]; then
    echo "FAIL gov emit $gestem: exit $status: $(head -n 1 "$tmp/gov-$gestem.err")"
    fail=$((fail + 1))
    return 0
  fi
  gelines=$(wc -l <"$tmp/gov-$gestem.json" | tr -d ' ')
  if [ "$gelines" -ne $(($# * 3)) ]; then
    echo "FAIL gov emit $gestem: want $(($# * 3)) lines, got $gelines"
    fail=$((fail + 1))
  fi
  gerow=0
  for gename in "$@"; do
    gehead=$(awk -v n=$((gerow + 1)) 'NR==n' "$tmp/gov-$gestem.json" | cut -c1-80)
    awk -v n=$((gerow + 2)) 'NR==n' "$tmp/gov-$gestem.json" >"$tmp/gov-$gestem-$gename.json"
    geclose=$(awk -v n=$((gerow + 3)) 'NR==n' "$tmp/gov-$gestem.json")
    gecirc=$(cut -c1-120 "$tmp/gov-$gestem-$gename.json")
    geok=1
    case "$gehead" in
      '{"notary-gov":1,"name":"'"$gename"'","model":{'*) ;;
      *) geok=0 ;;
    esac
    case "$gecirc" in
      '{"notary-plonkish":1,"field":"bn254-fr","circuits":[{"circuit":{"name":"gov.'"$gename"'",'*) ;;
      *) geok=0 ;;
    esac
    satst=0
    satgot=$(build/sattool "$tmp/gov-$gestem-$gename.json" 2>&1) || satst=$?
    if [ "$geok" -ne 1 ] || [ "$geclose" != "}" ] || [ "$satst" -ne 0 ] || [ "$satgot" != "ok: 1 circuits, 1 witnesses" ]; then
      echo "FAIL gov emit $gestem $gename: sattool exit $satst ($satgot), shape $geok, last line '$geclose'"
      fail=$((fail + 1))
    else
      govemit=$((govemit + 1))
    fi
    gerow=$((gerow + 3))
  done
  status=0
  build/langc --model "$govm" --scorer "$govs" build "test/gov/$gestem.lang" --gov "$tmp/gov-$gestem-again.json" >/dev/null 2>&1 || status=$?
  if [ "$status" -ne 0 ] || ! cmp -s "$tmp/gov-$gestem.json" "$tmp/gov-$gestem-again.json"; then
    echo "FAIL gov repeat $gestem: exit $status, or run 2 is not bit-exact"
    fail=$((fail + 1))
  else
    govrepeat=$((govrepeat + 1))
  fi
}
gov_emit emit1 pfMain
gov_emit emit2 pfOne pfTwo
if [ "$govemit" -ne 3 ]; then
  echo "FAIL gov emit: expected 3 modules, got $govemit"
  fail=$((fail + 1))
fi
echo "gov emit: $govemit modules"
if [ "$govrepeat" -ne 2 ]; then
  echo "FAIL gov repeat: expected 2 runs, got $govrepeat"
  fail=$((fail + 1))
fi
echo "gov repeat: $govrepeat runs bit-exact"

govgood=0
govbad=0
govamendline='{"amend":"g","entry":"amMain","winner":0,"score":209,"floor":0,"k":13,"rows":4096,"public_count":40,"model_sha256":"fd543533801b5df71834d7fc3fefb2138af3a1234c4e7df72796fd4564e11883","scorer_sha256":"a52560703e602489d967adf981bb7e61654051018b9cade4b57b7aa227e23b63","trace_digest":"956485a0c76c8cf17d31477bb51be1c6d69670d39975c5318214cbf595173e39"}'
gov_q() {
  # $1 = DB, $2 = name: the query line, or MISSING.
  build/langc --db "$1" query name "$2" 2>/dev/null || echo MISSING
}
gov_amend_good() {
  # $1 = tag, $2 = DB, $3 = the store_add counts line. The g of the DB must be the g of want-g.lang.
  status=0
  build/langc --db "$2" --model "$govm" --scorer "$govs" amend test/gov/emit1.lang >"$tmp/gov-$1.out" 2>"$tmp/gov-$1.err" || status=$?
  galines=$(wc -l <"$tmp/gov-$1.out" | tr -d ' ')
  gacounts=$(head -n 1 "$tmp/gov-$1.out")
  gaamend=$(tail -n 1 "$tmp/gov-$1.out")
  gagot=$(gov_q "$2" g)
  if [ "$status" -ne 0 ] || [ "$galines" -ne 2 ] || [ "$gacounts" != "$3" ] || [ "$gaamend" != "$govamendline" ] || [ "$gagot" != "$govwant" ] || [ -s "$tmp/gov-$1.err" ]; then
    echo "FAIL gov amend good $1: exit $status, $galines lines, counts $gacounts, g $gagot"
    fail=$((fail + 1))
  else
    govgood=$((govgood + 1))
  fi
}
gov_amend_bad() {
  # $1 = guest stem, $2 = DB, $3 = byte copy of the DB ("" = the DB must not exist),
  # $4 = target name, $5 = constraint text of the amend fault line.
  status=0
  build/langc --db "$2" --model "$govm" --scorer "$govs" amend "test/gov/$1.lang" >"$tmp/gov-$1.out" 2>"$tmp/gov-$1.err" || status=$?
  gbfault=$(tail -n 1 "$tmp/gov-$1.out")
  first=$(head -n 1 "$tmp/gov-$1.err")
  gbdb=SAME
  if [ -z "$3" ]; then
    [ ! -e "$2" ] || gbdb=CREATED
  else
    cmp -s "$2" "$3" || gbdb=DIFFER
  fi
  gbok=1
  case "$status:$gbdb:$first" in
    "1:SAME:langc: GOV_AMEND: "*) ;;
    *) gbok=0 ;;
  esac
  if [ "$gbok" -ne 1 ] || [ "$gbfault" != "{\"fault\":\"amend\",\"hash\":\"\",\"name\":\"$4\",\"constraint\":\"$5\"}" ]; then
    echo "FAIL gov amend bad $1: exit $status, DB $gbdb, $first, $gbfault"
    fail=$((fail + 1))
  else
    govbad=$((govbad + 1))
  fi
}
build/langc --db "$tmp/gov-want.db" add test/gov/want-g.lang >/dev/null 2>&1 || true
govwant=$(gov_q "$tmp/gov-want.db" g)
case "$govwant" in
  '{"name":"g","hash":"'*) ;;
  *) echo "FAIL gov amend oracle: the query of want-g.lang gave $govwant"; fail=$((fail + 1)) ;;
esac
build/langc --db "$tmp/gov-dep.db" add test/gov/seed-dep.lang >/dev/null 2>&1 || true
cp "$tmp/gov-dep.db" "$tmp/gov-dep.keep" || true
cp "$tmp/gov-dep.db" "$tmp/gov-live.db" || true
build/langc --db "$tmp/gov-type.db" add test/gov/seed-type.lang >/dev/null 2>&1 || true
cp "$tmp/gov-type.db" "$tmp/gov-type.keep" || true
govg0=$(gov_q "$tmp/gov-live.db" g)
govd0=$(gov_q "$tmp/gov-live.db" dep)
gov_amend_good fresh "$tmp/gov-fresh.db" '{"defs":1,"types":1,"refs":0,"names":1,"repointed":0}'
gov_amend_good live "$tmp/gov-live.db" '{"defs":2,"types":0,"refs":1,"names":0,"repointed":2}'
govd1=$(gov_q "$tmp/gov-live.db" dep)
case "$govd1" in
  "$govd0") govd1=SAME ;;
  '{"name":"dep","hash":"'*) ;;
  *) govd1=BAD ;;
esac
if [ "$govg0" = "$govwant" ] || [ "$govd1" = SAME ] || [ "$govd1" = BAD ]; then
  echo "FAIL gov amend good live: the repoint did not move g and dep (g before: $govg0, dep after: $govd1)"
  fail=$((fail + 1))
fi
gov_amend_bad bad-invalid "$tmp/gov-nocreate.db" "" g "no valid candidate"
gov_amend_bad bad-floor "$tmp/gov-dep.db" "$tmp/gov-dep.keep" g "score below floor"
gov_amend_bad bad-proof "$tmp/gov-dep.db" "$tmp/gov-dep.keep" g "GOV_PROOF"
gov_amend_bad bad-type "$tmp/gov-dep.db" "$tmp/gov-dep.keep" g "store_add refused"
gov_amend_bad bad-recheck "$tmp/gov-type.db" "$tmp/gov-type.keep" T "TYPE_MISMATCH"
if [ "$govgood" -ne 2 ] || [ "$govbad" -ne 5 ]; then
  echo "FAIL gov amend: expected 2 good and 5 bad, got $govgood and $govbad"
  fail=$((fail + 1))
fi
echo "gov amend: $govgood good / $govbad bad refused"

govref=0
gov_refuse() {
  # $1 = exit status, $2 = start of stderr line 1 after "langc: ", $3.. = langc arguments.
  # No output file (gov-x.json, gov-x.elf, gov-x.db) may exist after the run.
  grwant=$1
  grpre=$2
  shift 2
  rm -f "$tmp/gov-x.json" "$tmp/gov-x.elf" "$tmp/gov-x.db"
  status=0
  build/langc "$@" >/dev/null 2>"$tmp/gov-x.err" || status=$?
  first=$(head -n 1 "$tmp/gov-x.err")
  grok=1
  case "$status:$first" in
    "$grwant:langc: $grpre"*) ;;
    *) grok=0 ;;
  esac
  if [ "$grok" -ne 1 ] || [ -e "$tmp/gov-x.json" ] || [ -e "$tmp/gov-x.elf" ] || [ -e "$tmp/gov-x.db" ]; then
    echo "FAIL gov refusal ($*): want exit $grwant and $grpre, got $status: $first"
    fail=$((fail + 1))
  fi
  govref=$((govref + 1))
}
{ printf 'XXXX'; tail -c +5 "$govm"; } >"$tmp/gov-bad.nmod"
printf 'BAD!' >"$tmp/gov-bad.scorer"
gov_refuse 2 "USAGE: -: build --gov needs --model PATH and --scorer PATH" build test/gov/emit1.lang --gov "$tmp/gov-x.json"
gov_refuse 2 "USAGE: -: build --gov needs --model PATH and --scorer PATH" --model "$govm" build test/gov/emit1.lang --gov "$tmp/gov-x.json"
gov_refuse 2 "USAGE: -: build --gov needs --model PATH and --scorer PATH" --scorer "$govs" build test/gov/emit1.lang --gov "$tmp/gov-x.json"
gov_refuse 2 "USAGE: -: amend needs --model PATH and --scorer PATH" --db "$tmp/gov-x.db" amend test/gov/emit1.lang
gov_refuse 2 "USAGE: -: amend needs --model PATH and --scorer PATH" --db "$tmp/gov-x.db" --model "$govm" amend test/gov/emit1.lang
gov_refuse 2 "USAGE: -: amend needs --model PATH and --scorer PATH" --db "$tmp/gov-x.db" --scorer "$govs" amend test/gov/emit1.lang
gov_refuse 2 "USAGE: -: --model and --scorer are valid only with build --gov and amend" --model "$govm" --scorer "$govs" check test/gov/emit1.lang
gov_refuse 2 "USAGE: -: --model and --scorer are valid only with build --gov and amend" --model "$govm" check test/gov/emit1.lang
gov_refuse 2 "USAGE: -: --model and --scorer are valid only with build --gov and amend" --model "$govm" --scorer "$govs" build test/gov/emit1.lang --riscv "$tmp/gov-x.elf"
gov_refuse 2 "USAGE: -: no governance entry" --model "$govm" --scorer "$govs" build test/gov/no-entry.lang --gov "$tmp/gov-x.json"
gov_refuse 2 "USAGE: -: no amend entry" --db "$tmp/gov-x.db" --model "$govm" --scorer "$govs" amend test/gov/no-entry.lang
gov_refuse 2 "USAGE: -: amend requires exactly one govAmend entry" --db "$tmp/gov-x.db" --model "$govm" --scorer "$govs" amend test/gov/emit2.lang
gov_refuse 2 "USAGE: -: build takes one target" --model "$govm" --scorer "$govs" build test/gov/emit1.lang --gov "$tmp/gov-x.json" --riscv "$tmp/gov-x.elf"
gov_refuse 1 "GOV_MODEL_SIZE: " --model "$govm" --scorer "$govs" build test/gov/wrong-size.lang --gov "$tmp/gov-x.json"
gov_refuse 1 "GOV_MODEL_FMT: " --model "$tmp/gov-bad.nmod" --scorer "$govs" build test/gov/emit1.lang --gov "$tmp/gov-x.json"
gov_refuse 1 "GOV_MODEL_FMT: " --db "$tmp/gov-x.db" --model "$tmp/gov-bad.nmod" --scorer "$govs" amend test/gov/emit1.lang
gov_refuse 1 "GOV_SCORER: " --model "$govm" --scorer "$tmp/gov-bad.scorer" build test/gov/emit1.lang --gov "$tmp/gov-x.json"
gov_refuse 1 "GOV_SCORER: " --db "$tmp/gov-x.db" --model "$govm" --scorer "$tmp/gov-bad.scorer" amend test/gov/emit1.lang
gov_refuse 1 "GOV_PROOF: " --model "$govm" --scorer "$govs" build test/gov/bad-proof.lang --gov "$tmp/gov-x.json"
awk 'BEGIN { for (i = 0; i < 4307; i++) printf "A" }' </dev/null >"$tmp/gov-big.scorer"
gov_refuse 1 "GOV_SCORER: " --model "$govm" --scorer "$tmp/gov-big.scorer" build test/gov/emit1.lang --gov "$tmp/gov-x.json"
if [ "$govref" -ne 20 ]; then
  echo "FAIL gov refusals: expected 20, got $govref"
  fail=$((fail + 1))
fi
echo "gov refusals: $govref checked"

# S9 U4: independent verifier (build/govtool), SHA-256 byte pins, test/govcheck/ negative fixtures, and gov check rows.
g4m=test/gov/fixture.nmod
g4s=test/gov/fixture.scorer
if [ ! -f "$tmp/gov-emit1.json" ]; then
  build/langc --model "$g4m" --scorer "$g4s" build test/gov/emit1.lang --gov "$tmp/gov-emit1.json" >/dev/null 2>&1 || true
fi
if [ ! -f "$tmp/gov-emit2.json" ]; then
  build/langc --model "$g4m" --scorer "$g4s" build test/gov/emit2.lang --gov "$tmp/gov-emit2.json" >/dev/null 2>&1 || true
fi

g4ver=0
g4_verify_bundle() {
  # $1 = stem (emit1 or emit2), $2 = expected bundle count
  g4stem=$1
  g4wantn=$2
  g4file="$tmp/gov-$g4stem.json"
  status=0
  g4got=$(build/govtool --model "$g4m" --scorer "$g4s" "$g4file" 2>&1) || status=$?
  if [ "$status" -ne 0 ] || [ "$g4got" != "ok: $g4wantn bundles, $g4wantn proofs" ]; then
    echo "FAIL gov verify $g4stem: govtool exit $status ($g4got)"
    fail=$((fail + 1))
    return 0
  fi
  g4idx=0
  while [ "$g4idx" -lt "$g4wantn" ]; do
    g4line=$((g4idx * 3 + 2))
    awk -v n="$g4line" 'NR==n' "$g4file" >"$tmp/g4-sat-$g4stem-$g4idx.json"
    g4satst=0
    g4satgot=$(build/sattool "$tmp/g4-sat-$g4stem-$g4idx.json" 2>&1) || g4satst=$?
    if [ "$g4satst" -ne 0 ] || [ "$g4satgot" != "ok: 1 circuits, 1 witnesses" ]; then
      echo "FAIL gov verify $g4stem #$g4idx: sattool exit $g4satst ($g4satgot)"
      fail=$((fail + 1))
    else
      g4ver=$((g4ver + 1))
    fi
    g4idx=$((g4idx + 1))
  done
}
g4_verify_bundle emit1 1
g4_verify_bundle emit2 2
if [ "$g4ver" -ne 3 ]; then
  echo "FAIL gov verify: expected 3 valid, got $g4ver"
  fail=$((fail + 1))
fi
echo "gov verify: $g4ver valid (govtool + sattool)"
if build/govtool --check-layout --model "$g4m" --scorer "$g4s" "$tmp/gov-emit1.json" >"$tmp/g4-layout.out" 2>"$tmp/g4-layout.err"; then
  echo "gov layout: 4 noncanonical circuits refused"
else
  echo "FAIL gov layout: $(head -n 1 "$tmp/g4-layout.err")"
  fail=$((fail + 1))
fi

g4mis=0
for g4pair in \
  gov-emit1.json:test/gov/emit1.lang:b77e5af7d886a0de50904e7fcc665d7fdb28bf830368b9b7b26d4f783e65d5ec \
  gov-emit2.json:test/gov/emit2.lang:e7a639d2013b180c39f2d994c55dcdba25318d547c24f0abdd0326d7d40995b5
do
  g4bfile=${g4pair%%:*}
  g4brest=${g4pair#*:}
  g4bsrc=${g4brest%%:*}
  g4bwant=${g4brest#*:}
  g4bout2="$tmp/g4-re-$g4bfile"
  rm -f "$g4bout2"
  status=0
  build/langc --model "$g4m" --scorer "$g4s" build "$g4bsrc" --gov "$g4bout2" >/dev/null 2>"$tmp/g4b.err" || status=$?
  g4bgot=""
  if [ -f "$tmp/$g4bfile" ]; then
    g4bgot=$(shasum -a 256 "$tmp/$g4bfile" | cut -c1-64)
  fi
  if [ "$status" -ne 0 ] || [ ! -f "$tmp/$g4bfile" ] || [ ! -f "$g4bout2" ] || ! cmp -s "$tmp/$g4bfile" "$g4bout2" || [ "$g4bgot" != "$g4bwant" ]; then
    echo "FAIL gov bytes $g4bfile: build2=$status want $g4bwant, got ${g4bgot:-missing}"
    fail=$((fail + 1))
    g4mis=$((g4mis + 1))
  fi
done
echo "gov bytes: 2 outputs pinned, $g4mis mismatches"

g4bad=0
while read -r g4f g4code; do
  status=0
  build/govtool --model "$g4m" --scorer "$g4s" "test/govcheck/$g4f" >"$tmp/g4m.out" 2>"$tmp/g4m.err" || status=$?
  first=$(head -n 1 "$tmp/g4m.err")
  case "$status:$first" in
    "1:govtool: $g4code: "*) ;;
    *) echo "FAIL gov bad $g4f: want exit 1 $g4code, got $status: $first"; fail=$((fail + 1)) ;;
  esac
  g4bad=$((g4bad + 1))
done <test/govcheck/expect.txt

g4_bad_cli() {
  g4blabel=$1
  g4brc=$2
  g4bcode=$3
  shift 3
  status=0
  "$@" >"$tmp/g4m.out" 2>"$tmp/g4m.err" || status=$?
  first=$(head -n 1 "$tmp/g4m.err")
  case "$status:$first" in
    "$g4brc:govtool: $g4bcode: "*) ;;
    *) echo "FAIL gov bad $g4blabel: want exit $g4brc $g4bcode, got $status: $first"; fail=$((fail + 1)) ;;
  esac
  g4bad=$((g4bad + 1))
}

g4_bad_mut() {
  # $1=tag, $2=literal find on line 2, $3=literal replace, $4=govtool code, $5=sattool code (or "")
  g4mtag=$1
  G4_PAT=$2
  G4_REP=$3
  g4mgc=$4
  g4msc=$5
  export G4_PAT G4_REP
  awk 'BEGIN { pat = ENVIRON["G4_PAT"]; rep = ENVIRON["G4_REP"] } NR==2 { i = index($0, pat); if (i > 0) $0 = substr($0, 1, i - 1) rep substr($0, i + length(pat)) } { print }' "$tmp/gov-emit1.json" >"$tmp/g4-mut-$g4mtag.json"
  if cmp -s "$tmp/gov-emit1.json" "$tmp/g4-mut-$g4mtag.json"; then
    echo "FAIL gov bad mut-$g4mtag: mutation did not alter bundle"
    fail=$((fail + 1))
    g4bad=$((g4bad + 1))
    return 0
  fi
  status=0
  build/govtool --model "$g4m" --scorer "$g4s" "$tmp/g4-mut-$g4mtag.json" >"$tmp/g4m.out" 2>"$tmp/g4m.err" || status=$?
  first=$(head -n 1 "$tmp/g4m.err")
  g4mok=1
  case "$status:$first" in
    "1:govtool: $g4mgc: "*) ;;
    *) g4mok=0 ;;
  esac
  if [ "$g4mok" -ne 1 ]; then
    echo "FAIL gov bad mut-$g4mtag govtool: want exit 1 $g4mgc, got $status: $first"
    fail=$((fail + 1))
  elif [ -n "$g4msc" ]; then
    awk 'NR==2' "$tmp/g4-mut-$g4mtag.json" >"$tmp/g4-mut-$g4mtag-l2.json"
    g4satst=0
    build/sattool "$tmp/g4-mut-$g4mtag-l2.json" >"$tmp/g4s.out" 2>"$tmp/g4s.err" || g4satst=$?
    g4sfirst=$(head -n 1 "$tmp/g4s.err")
    case "$g4satst:$g4sfirst" in
      "1:sattool: $g4msc: "*) ;;
      *) echo "FAIL gov bad mut-$g4mtag sattool: want exit 1 $g4msc, got $g4satst: $g4sfirst"; fail=$((fail + 1)) ;;
    esac
  fi
  g4bad=$((g4bad + 1))
}

if [ ! -f "$tmp/gov-bad.nmod" ]; then
  { printf 'XXXX'; tail -c +5 "$g4m"; } >"$tmp/gov-bad.nmod"
fi
if [ ! -f "$tmp/gov-bad.scorer" ]; then
  printf 'BAD!' >"$tmp/gov-bad.scorer"
fi
: >"$tmp/g4-empty.nmod"
g4_bad_cli bad-model-fmt 1 GOV_MODEL_FMT build/govtool --model "$tmp/gov-bad.nmod" --scorer "$g4s" "$tmp/gov-emit1.json"
g4_bad_cli bad-model-size 1 GOV_MODEL_SIZE build/govtool --model "$tmp/g4-empty.nmod" --scorer "$g4s" "$tmp/gov-emit1.json"
g4_bad_cli bad-scorer-fmt 1 GOV_SCORER build/govtool --model "$g4m" --scorer "$tmp/gov-bad.scorer" "$tmp/gov-emit1.json"
g4_bad_mut gate '{"-":{"f":[11,0]}}' '{"-":{"f":[10,0]}}' GOV_PROOF SAT_GATE
g4_bad_mut lookup '"tables":[{"f":[12,0]}]' '"tables":[{"f":[0,0]}]' GOV_PROOF SAT_LOOKUP
g4_bad_mut copy '[{"col":"advice","index":1,"row":0},{"col":"instance","index":0,"row":0}]' '[{"col":"advice","index":1,"row":0},{"col":"instance","index":0,"row":1}]' GOV_PROOF SAT_COPY
g4_bad_mut feat '"instance":[["0x6",' '"instance":[["0x7",' GOV_SCORER ""
g4_bad_mut r4ok ',"0x0","0xd1","0x0","0x1"]]}}]}' ',"0x0","0xd1","0x0","0x0"]]}}]}' GOV_AMEND ""
g4_bad_cli usage-no-args 2 USAGE build/govtool
g4_bad_cli usage-no-model 2 USAGE build/govtool --scorer "$g4s" "$tmp/gov-emit1.json"
g4_bad_cli usage-no-scorer 2 USAGE build/govtool --model "$g4m" "$tmp/gov-emit1.json"
g4_bad_cli usage-bad-flag 2 USAGE build/govtool --bogus "$g4m" --scorer "$g4s" "$tmp/gov-emit1.json"
g4_bad_cli usage-missing-file 2 USAGE build/govtool --model "$g4m" --scorer "$g4s" "$tmp/no-such-gov-bundle.json"

awk 'BEGIN { printf "NSCR%c%c%c%c%c%c%c%c%c%c%c%c", 1,0,0,0, 64,0,0,0, 30,0,0,0; for (i = 0; i < 2012; i++) printf "%c", 0 }' </dev/null >"$tmp/g4-over.scorer"
cat >"$tmp/g4-over.json" <<'EOF'
{"notary-gov":1,"name":"pfMain","model":{"sha256":"fd543533801b5df71834d7fc3fefb2138af3a1234c4e7df72796fd4564e11883","bytes":6924,"max_tok":8},"scorer":{"sha256":"2a004f5028f67b7bd71ca8d97deeb448e4a28194aa46e55897122bec3988b06f","d_in":64,"h":30},"mem":{"model":6924,"infer":942637056,"pop":524288,"scorer":1048576,"peak":944216844,"max":4000000000},"seed":"2a7da0d8046e2239eb9d1e08395ee03e397ed29f5823edbb0179aae4fb4b92f1","pop":32,"gens":1,"floor":0,"trace":[{"gen":0,"elite":0,"score":0,"digest":"0000000000000000000000000000000000000000000000000000000000000000"}],"winner":{"index":0,"score":0,"name":"67","src":"6465662067203a20553634203a3d2037"},"proof":{"k":16,"rows":65605,"public_count":2084},"plonkish":
{"notary-plonkish":1,"field":"bn254-fr","circuits":[]}
}
EOF
status=0
build/govtool --model "$g4m" --scorer "$tmp/g4-over.scorer" "$tmp/g4-over.json" >"$tmp/g4m.out" 2>"$tmp/g4m.err" || status=$?
first=$(head -n 1 "$tmp/g4m.err")
case "$status:$first" in
  "1:govtool: GOV_PROOF: static proof rows 65605 exceeds k<=16 bound 65530"*) ;;
  *) echo "FAIL gov bad proof-rows-over: want exit 1 GOV_PROOF static rows bound, got $status: $first"; fail=$((fail + 1)) ;;
esac
g4bad=$((g4bad + 1))

if [ "$g4bad" -ne 32 ]; then
  echo "FAIL gov bad rows: expected 32, got $g4bad"
  fail=$((fail + 1))
fi
echo "gov bad rows: $g4bad checked"

status=0
got=$(build/govchecktool --check-rows 2>&1) || status=$?
g4okrows=$(printf '%s\n' "$got" | rg -c '^ok ' || echo 0)
last=$(printf '%s\n' "$got" | tail -n 1)
if [ "$status" -ne 0 ] || [ "$g4okrows" -ne 25 ] || [ "$last" != "gov check rows: 25 checked" ]; then
  echo "FAIL govchecktool --check-rows: exit $status, ok=$g4okrows ($last)"
  fail=$((fail + 1))
fi
echo "gov check rows: $g4okrows checked"

# S10 U2: canonical formatter, hash invariance, and check --json.
u2_fdiff=0
status=0
got=$(build/fmttool unit 2>&1) || status=$?
if [ "$status" -ne 0 ] || [ "$got" != "fmttool unit: ok" ]; then
  echo "FAIL fmttool unit: exit $status: $got"
  fail=$((fail + 1))
  u2_fdiff=$((u2_fdiff + 1))
fi

u2_ex_list=$(rg --files examples | rg '\.lang$' | rg -v '^examples/skill/' | LC_ALL=C sort)
status=0
got=$(build/fmttool fixed $u2_ex_list 2>&1) || status=$?
if [ "$status" -ne 0 ] || [ "$got" != "43 files / 0 skipped / 0 diffs" ]; then
  echo "FAIL fmttool fixed examples: exit $status: $got"
  fail=$((fail + 1))
  u2_fdiff=$((u2_fdiff + 1))
fi

u2_ts_list=$(rg --files test | rg '\.lang$' | rg -v '^test/tokens/' | LC_ALL=C sort)
status=0
got=$(build/fmttool fixed $u2_ts_list 2>&1) || status=$?
if [ "$status" -ne 0 ] || [ "$got" != "321 files / 20 skipped / 0 diffs" ]; then
  echo "FAIL fmttool fixed test: exit $status: $got"
  fail=$((fail + 1))
  u2_fdiff=$((u2_fdiff + 1))
fi

u2_ex_chk=0
for prog in examples/*.lang; do
  if build/langc fmt "$prog" >"$tmp/u2-ex.lang" 2>"$tmp/u2-ex.err"; then
    out=$(build/langc $(kit examples/kit.txt "${prog#examples/}") check "$tmp/u2-ex.lang" 2>&1) || true
    if [ "$out" != "ok" ]; then
      echo "FAIL fmt+check $prog: $out"
      fail=$((fail + 1))
      u2_fdiff=$((u2_fdiff + 1))
    fi
  else
    echo "FAIL fmt $prog: $(head -n 1 "$tmp/u2-ex.err")"
    fail=$((fail + 1))
    u2_fdiff=$((u2_fdiff + 1))
  fi
  u2_ex_chk=$((u2_ex_chk + 1))
done
if [ "$u2_ex_chk" -ne 42 ]; then
  echo "FAIL fmt+check examples count: expected 42, got $u2_ex_chk"
  fail=$((fail + 1))
  u2_fdiff=$((u2_fdiff + 1))
fi

build/langc fmt examples/functions.lang >"$tmp/u2-canon.lang" 2>"$tmp/u2-fc.err"
status=0
build/langc fmt --check "$tmp/u2-canon.lang" >"$tmp/u2-fc.out" 2>"$tmp/u2-fc.err" || status=$?
if [ "$status" -ne 0 ] || [ -s "$tmp/u2-fc.out" ] || [ -s "$tmp/u2-fc.err" ]; then
  echo "FAIL fmt --check canonical: exit $status"
  fail=$((fail + 1))
  u2_fdiff=$((u2_fdiff + 1))
fi

printf 'def a : U64 := 1\n' >"$tmp/u2-noncanon.lang"
status=0
build/langc fmt --check "$tmp/u2-noncanon.lang" >"$tmp/u2-fc.out" 2>"$tmp/u2-fc.err" || status=$?
first=$(head -n 1 "$tmp/u2-fc.err")
if [ "$status" -ne 1 ] || [ -s "$tmp/u2-fc.out" ] || [ "$first" != "langc: FMT_DIFF: -: $tmp/u2-noncanon.lang is not in the canonical form" ]; then
  echo "FAIL fmt --check noncanonical: exit $status: $first"
  fail=$((fail + 1))
  u2_fdiff=$((u2_fdiff + 1))
fi

printf 'def a : U64 := 0xGG\n' >"$tmp/u2-badlex.lang"
status=0
build/langc fmt "$tmp/u2-badlex.lang" >"$tmp/u2-fc.out" 2>"$tmp/u2-fc.err" || status=$?
first=$(head -n 1 "$tmp/u2-fc.err")
case "$status:$first" in
  "1:langc: LEX_CHAR: -: "*) ;;
  *) echo "FAIL fmt lex refusal: exit $status: $first"; fail=$((fail + 1)); u2_fdiff=$((u2_fdiff + 1)) ;;
esac

status=0
build/langc fmt "$tmp/u2-no-such.lang" >"$tmp/u2-fc.out" 2>"$tmp/u2-fc.err" || status=$?
first=$(head -n 1 "$tmp/u2-fc.err")
case "$status:$first" in
  "2:langc: IO: -: "*) ;;
  *) echo "FAIL fmt io fault: exit $status: $first"; fail=$((fail + 1)); u2_fdiff=$((u2_fdiff + 1)) ;;
esac
echo "fmt fixed point: 43 examples / 321 tests / $u2_fdiff diffs"

u2_hi_n=0
u2_hi_diff=0
if command -v sqlite3 >/dev/null 2>&1; then
  for u2_f in $(rg --files test/db | rg '\.lang$' | LC_ALL=C sort) examples/*.lang; do
    case "$u2_f" in
      examples/*.lang)
        if [ -n "$(kit examples/kit.txt "${u2_f#examples/}")" ]; then
          continue
        fi
        ;;
    esac
    u2_hi_n=$((u2_hi_n + 1))
    u2_dba="$tmp/u2-hi-a-$u2_hi_n.db"
    u2_dbb="$tmp/u2-hi-b-$u2_hi_n.db"
    if ! build/langc --db "$u2_dba" add "$u2_f" >/dev/null 2>&1 ||
       ! build/langc fmt "$u2_f" >"$tmp/u2-hi.lang" 2>/dev/null ||
       ! build/langc --db "$u2_dbb" add "$tmp/u2-hi.lang" >/dev/null 2>&1; then
      echo "FAIL fmt hash invariance run: $u2_f"
      fail=$((fail + 1))
      u2_hi_diff=$((u2_hi_diff + 1))
      continue
    fi
    u2_ra=$(sqlite3 "$u2_dba" "SELECT namespace, name, hex(hash) FROM names ORDER BY 1, 2")
    u2_rb=$(sqlite3 "$u2_dbb" "SELECT namespace, name, hex(hash) FROM names ORDER BY 1, 2")
    if [ -z "$u2_ra" ] || [ "$u2_ra" != "$u2_rb" ]; then
      echo "FAIL fmt hash invariance mismatch: $u2_f"
      fail=$((fail + 1))
      u2_hi_diff=$((u2_hi_diff + 1))
    fi
  done
  if [ "$u2_hi_n" -ne 38 ]; then
    echo "FAIL fmt hash invariance count: expected 38, got $u2_hi_n"
    fail=$((fail + 1))
  fi
else
  echo "FAIL fmt hash invariance: no sqlite3 CLI"
  fail=$((fail + 1))
  u2_hi_diff=1
fi
echo "fmt hash invariance: $u2_hi_n fixtures / $u2_hi_diff mismatches"

u2_cj_ok=0
u2_cj_ref=0
u2_cj_use=0

u2_cj_expect() {
  u2_c_tag=$1
  u2_c_rc=$2
  u2_c_want=$3
  u2_c_err=$4
  shift 4
  status=0
  "$@" >"$tmp/u2-cj.out" 2>"$tmp/u2-cj.err" || status=$?
  u2_c_got=$(cat "$tmp/u2-cj.out")
  u2_c_first=$(head -n 1 "$tmp/u2-cj.err")
  if [ "$status" -ne "$u2_c_rc" ] || [ "$u2_c_got" != "$u2_c_want" ]; then
    echo "FAIL check json $u2_c_tag: want rc=$u2_c_rc [$u2_c_want], got rc=$status [$u2_c_got]"
    fail=$((fail + 1))
    return 0
  fi
  if [ -n "$u2_c_want" ]; then
    u2_c_lines=$(wc -l <"$tmp/u2-cj.out" | tr -d ' ')
    if [ "$u2_c_lines" -ne 1 ]; then
      echo "FAIL check json $u2_c_tag: want 1 line + LF, got $u2_c_lines lines"
      fail=$((fail + 1))
    fi
  elif [ -s "$tmp/u2-cj.out" ]; then
    echo "FAIL check json $u2_c_tag: expected empty stdout"
    fail=$((fail + 1))
  fi
  if [ -z "$u2_c_err" ]; then
    if [ -s "$tmp/u2-cj.err" ]; then
      echo "FAIL check json $u2_c_tag: expected empty stderr, got $u2_c_first"
      fail=$((fail + 1))
    fi
  else
    case "$u2_c_first" in
      "$u2_c_err"*) ;;
      *) echo "FAIL check json $u2_c_tag stderr: want [$u2_c_err*], got [$u2_c_first]"; fail=$((fail + 1)) ;;
    esac
  fi
}

u2_cj_expect laws-ok 0 \
  '{"schema":"notary-check-v1","ok":true,"counts":{"parsed":21,"typed":21,"laws":17},"diagnostics":[]}' \
  "" build/langc --kit check --json examples/laws.lang
u2_cj_ok=$((u2_cj_ok + 1))

printf 'def v : U64 := 1\ndef p : Path U64 1 1 := refl\n' >"$tmp/u2-cj-ok.lang"
u2_cj_expect guest-ok 0 \
  '{"schema":"notary-check-v1","ok":true,"counts":{"parsed":2,"typed":2,"laws":1},"diagnostics":[]}' \
  "" build/langc check --json "$tmp/u2-cj-ok.lang"
u2_cj_ok=$((u2_cj_ok + 1))

printf 'def a : U64 := 0xGG\n' >"$tmp/u2-cj-lex.lang"
u2_cj_expect lex-refuse 1 \
  "{\"schema\":\"notary-check-v1\",\"ok\":false,\"counts\":{\"parsed\":0,\"typed\":0,\"laws\":0},\"diagnostics\":[{\"code\":\"LEX_CHAR\",\"def\":\"\",\"message\":\"$tmp/u2-cj-lex.lang:1:16: a hex literal needs at least one lowercase hex digit after 0x\",\"hint\":\"Remove the unexpected character or use lowercase hex digits after 0x.\"}]}" \
  "langc: LEX_CHAR: -: " build/langc check --json "$tmp/u2-cj-lex.lang"
u2_cj_ref=$((u2_cj_ref + 1))

printf 'def := 1\n' >"$tmp/u2-cj-parse.lang"
u2_cj_expect parse-refuse 1 \
  "{\"schema\":\"notary-check-v1\",\"ok\":false,\"counts\":{\"parsed\":0,\"typed\":0,\"laws\":0},\"diagnostics\":[{\"code\":\"PARSE_EXPECT\",\"def\":\"\",\"message\":\"$tmp/u2-cj-parse.lang:1:5: expected a definition name, found ':='\",\"hint\":\"Fix the syntax error at the reported line and column to match the expected token.\"}]}" \
  "langc: PARSE_EXPECT: -: " build/langc check --json "$tmp/u2-cj-parse.lang"
u2_cj_ref=$((u2_cj_ref + 1))

printf 'def p : Path U64 1 1 := refl\ndef bad : U64 := true\n' >"$tmp/u2-cj-check.lang"
u2_cj_expect check-refuse 1 \
  '{"schema":"notary-check-v1","ok":false,"counts":{"parsed":2,"typed":1,"laws":1},"diagnostics":[{"code":"TYPE_MISMATCH","def":"bad","message":"expected a term of type U64, found a term of type Bool","hint":"Change the term or its declared type annotation so both normalize to the same type."}]}' \
  "langc: TYPE_MISMATCH: bad: " build/langc check --json "$tmp/u2-cj-check.lang"
u2_cj_ref=$((u2_cj_ref + 1))

u2_cj_expect io-fault 2 \
  "{\"schema\":\"notary-check-v1\",\"ok\":false,\"counts\":{\"parsed\":0,\"typed\":0,\"laws\":0},\"diagnostics\":[{\"code\":\"IO\",\"def\":\"\",\"message\":\"cannot open $tmp/u2-cj-missing.lang\",\"hint\":\"Verify that the input and output paths exist and have the required permissions.\"}]}" \
  "langc: IO: -: " build/langc check --json "$tmp/u2-cj-missing.lang"
u2_cj_ref=$((u2_cj_ref + 1))

u2_cj_expect usage-dup-json 2 "" "langc: USAGE: -: duplicate --json" build/langc check --json --json examples/laws.lang
u2_cj_use=$((u2_cj_use + 1))
u2_cj_expect usage-json-nopath 2 "" "langc: USAGE: -: check --json needs a program path" build/langc check --json
u2_cj_use=$((u2_cj_use + 1))
u2_cj_expect usage-json-after 2 "" "langc: USAGE: -: too many arguments" build/langc check examples/laws.lang --json
u2_cj_use=$((u2_cj_use + 1))
u2_cj_expect usage-json-fmt 2 "" "langc: USAGE: -: --json is valid only with check" build/langc fmt --json examples/laws.lang
u2_cj_use=$((u2_cj_use + 1))
u2_cj_expect usage-json-eval 2 "" "langc: USAGE: -: --json is valid only with check" build/langc eval examples/functions.lang id --json
u2_cj_use=$((u2_cj_use + 1))
u2_cj_expect usage-dup-check 2 "" "langc: USAGE: -: duplicate --check" build/langc fmt --check --check examples/laws.lang
u2_cj_use=$((u2_cj_use + 1))
u2_cj_expect usage-check-out 2 "" "langc: USAGE: -: --check is valid only with fmt" build/langc check --check examples/laws.lang
u2_cj_use=$((u2_cj_use + 1))
u2_cj_expect usage-check-after 2 "" "langc: USAGE: -: too many arguments" build/langc fmt examples/laws.lang --check
u2_cj_use=$((u2_cj_use + 1))

echo "check json: $u2_cj_ok ok / $u2_cj_ref refused / $u2_cj_use usage"

# S10 U3: query forms (callers, type, find-by-signature)
u3_q_n=0
u3_q_db="$tmp/u3-query.db"
printf 'def a1 : U64 := 1\ndef a2 : U64 := a1\ndef a3 : U64 := a2\ndef f1 : U64 -> U64 := fun (x : U64) => x\ndef f2 : U64 -> U64 := fun (x : U64) => a1\n' >"$tmp/u3-hop.lang"
if ! build/langc --db "$u3_q_db" add test/db/base.lang >"$tmp/u3-add1.out" 2>"$tmp/u3-add1.err" \
  || ! build/langc --db "$u3_q_db" add "$tmp/u3-hop.lang" >"$tmp/u3-add2.out" 2>"$tmp/u3-add2.err"; then
  echo "FAIL query s10: db seed failed"
  fail=$((fail + 1))
else
  u3_q_sha1=$(shasum "$u3_q_db" | awk '{print $1}')
  u3_q_names="Bit swap pick a1 a2 a3 f1 f2"
  for u3_q_nm in $u3_q_names; do
    u3_q_h=$(build/langc --db "$u3_q_db" query name "$u3_q_nm" | awk -F'"' '{print $8}')
    printf '%s %s\n' "$u3_q_nm" "$u3_q_h" >>"$tmp/u3-hashes.txt"
    build/langc --db "$u3_q_db" query refs "$u3_q_h" >"$tmp/u3-refs-$u3_q_nm.out"
    build/langc --db "$u3_q_db" query callers "$u3_q_h" >"$tmp/u3-callers-$u3_q_nm.out"
  done

  # Dual of refs and callers over every ordered pair (u, v)
  for u3_q_u in $u3_q_names; do
    u3_q_hu=$(awk -v k="$u3_q_u" '$1==k {print $2}' "$tmp/u3-hashes.txt")
    for u3_q_v in $u3_q_names; do
      u3_q_hv=$(awk -v k="$u3_q_v" '$1==k {print $2}' "$tmp/u3-hashes.txt")
      u3_q_in_r=0
      u3_q_in_c=0
      if rg -q -F "\"hash\":\"$u3_q_hv\"" "$tmp/u3-refs-$u3_q_u.out"; then u3_q_in_r=1; fi
      if rg -q -F "\"hash\":\"$u3_q_hu\"" "$tmp/u3-callers-$u3_q_v.out"; then u3_q_in_c=1; fi
      if [ "$u3_q_in_r" -ne "$u3_q_in_c" ]; then
        echo "FAIL query s10 dual: $u3_q_u -> $u3_q_v refs=$u3_q_in_r callers=$u3_q_in_c"
        fail=$((fail + 1))
      fi
      u3_q_n=$((u3_q_n + 1))
    done
  done

  # Direct callers of a1 (a2 and f2 only, not a3) vs transitive dependents (a2, a3, f2)
  u3_q_ha1=$(awk '$1=="a1" {print $2}' "$tmp/u3-hashes.txt")
  u3_q_a1_c=$(awk -F'"' '{print $4}' "$tmp/u3-callers-a1.out" | tr '\n' ',')
  if [ "$u3_q_a1_c" != "a2,f2," ]; then
    echo "FAIL query s10 callers a1: got [$u3_q_a1_c]"
    fail=$((fail + 1))
  fi
  u3_q_n=$((u3_q_n + 1))
  u3_q_a1_d=$(build/langc --db "$u3_q_db" query dependents "$u3_q_ha1" | awk -F'"' '{print $4}' | tr '\n' ',')
  if [ "$u3_q_a1_d" != "a2,a3,f2," ]; then
    echo "FAIL query s10 dependents a1: got [$u3_q_a1_d]"
    fail=$((fail + 1))
  fi
  u3_q_n=$((u3_q_n + 1))

  # type text matches expected surface type for named defs
  u3_q_check_type() {
    u3_q_ct_nm=$1
    u3_q_ct_want=$2
    u3_q_ct_h=$(awk -v k="$u3_q_ct_nm" '$1==k {print $2}' "$tmp/u3-hashes.txt")
    u3_q_ct_out=$(build/langc --db "$u3_q_db" query type "$u3_q_ct_h")
    u3_q_ct_got=$(printf '%s' "$u3_q_ct_out" | awk -F'"type_text":"' '{print $2}' | awk -F'"' '{print $1}')
    if [ "$u3_q_ct_got" != "$u3_q_ct_want" ]; then
      echo "FAIL query s10 type $u3_q_ct_nm: want [$u3_q_ct_want], got [$u3_q_ct_got]"
      fail=$((fail + 1))
    fi
    u3_q_n=$((u3_q_n + 1))
  }
  u3_q_check_type Bit "Type 0"
  u3_q_check_type swap "Sum Unit Unit -> Sum Unit Unit"
  u3_q_check_type pick "Sum Unit Unit -> Sum Unit Unit -> Sum Unit Unit"
  u3_q_check_type a1 "U64"
  u3_q_check_type f1 "U64 -> U64"

  # find-by-signature: hex form equals text form (single and multi-match)
  u3_q_hbit=$(awk '$1=="Bit" {print $2}' "$tmp/u3-hashes.txt")
  u3_q_thbit=$(build/langc --db "$u3_q_db" query type "$u3_q_hbit" | awk -F'"' '{print $8}')
  u3_q_fbs_h1=$(build/langc --db "$u3_q_db" query find-by-signature "$u3_q_thbit")
  u3_q_fbs_t1=$(build/langc --db "$u3_q_db" query find-by-signature "Type 0")
  if [ "$u3_q_fbs_h1" != "$u3_q_fbs_t1" ] || ! printf '%s' "$u3_q_fbs_h1" | rg -q -F '"name":"Bit"'; then
    echo "FAIL query s10 find-by-signature Type 0 mismatch"
    fail=$((fail + 1))
  fi
  u3_q_n=$((u3_q_n + 1))

  u3_q_hf1=$(awk '$1=="f1" {print $2}' "$tmp/u3-hashes.txt")
  u3_q_thf1=$(build/langc --db "$u3_q_db" query type "$u3_q_hf1" | awk -F'"' '{print $8}')
  u3_q_thf1_up=$(printf '%s' "$u3_q_thf1" | tr 'a-f' 'A-F')
  u3_q_fbs_h2=$(build/langc --db "$u3_q_db" query find-by-signature "$u3_q_thf1_up")
  u3_q_fbs_t2=$(build/langc --db "$u3_q_db" query find-by-signature "U64 -> U64")
  if [ "$u3_q_fbs_h2" != "$u3_q_fbs_t2" ] || [ "$(printf '%s\n' "$u3_q_fbs_t2" | wc -l | tr -d ' ')" -ne 2 ]; then
    echo "FAIL query s10 find-by-signature U64 -> U64 mismatch"
    fail=$((fail + 1))
  fi
  u3_q_n=$((u3_q_n + 1))

  # 0-row cases (text and hex) exit 0 with empty stdout
  u3_q_rc=0
  u3_q_z1=$(build/langc --db "$u3_q_db" query find-by-signature "Bool -> Bool" 2>"$tmp/u3-z1.err") || u3_q_rc=$?
  if [ "$u3_q_rc" -ne 0 ] || [ -n "$u3_q_z1" ] || [ -s "$tmp/u3-z1.err" ]; then
    echo "FAIL query s10 find-by-signature 0-row text: rc=$u3_q_rc out=[$u3_q_z1]"
    fail=$((fail + 1))
  fi
  u3_q_n=$((u3_q_n + 1))

  u3_q_zhash="0000000000000000000000000000000000000000000000000000000000000000"
  u3_q_rc=0
  u3_q_z2=$(build/langc --db "$u3_q_db" query find-by-signature "$u3_q_zhash" 2>"$tmp/u3-z2.err") || u3_q_rc=$?
  if [ "$u3_q_rc" -ne 0 ] || [ -n "$u3_q_z2" ] || [ -s "$tmp/u3-z2.err" ]; then
    echo "FAIL query s10 find-by-signature 0-row hex: rc=$u3_q_rc out=[$u3_q_z2]"
    fail=$((fail + 1))
  fi
  u3_q_n=$((u3_q_n + 1))

  # Fault checks
  u3_q_fault() {
    u3_q_ft_tag=$1
    u3_q_ft_want=$2
    shift 2
    u3_q_rc=0
    u3_q_out=$("$@" 2>"$tmp/u3-ft.err") || u3_q_rc=$?
    if [ "$u3_q_rc" -ne 1 ] || ! printf '%s' "$u3_q_out" | rg -q -F "\"constraint\":\"$u3_q_ft_want\""; then
      echo "FAIL query s10 $u3_q_ft_tag: rc=$u3_q_rc out=[$u3_q_out]"
      fail=$((fail + 1))
    fi
    u3_q_n=$((u3_q_n + 1))
  }
  u3_q_fault bad-hash-callers "bad hash" build/langc --db "$u3_q_db" query callers "not-a-hash"
  u3_q_fault bad-hash-type "bad hash" build/langc --db "$u3_q_db" query type "1234"
  u3_q_fault no-def-callers "no def" build/langc --db "$u3_q_db" query callers "$u3_q_zhash"
  u3_q_fault no-def-type "no def" build/langc --db "$u3_q_db" query type "$u3_q_zhash"
  u3_q_fault no-type "no type" build/langc --db "$u3_q_db" query type "$u3_q_thbit"
  u3_q_fault bad-sig-empty "bad signature" build/langc --db "$u3_q_db" query find-by-signature ""
  u3_q_fault bad-sig-prog "bad signature" build/langc --db "$u3_q_db" query find-by-signature "Bit -> Bit"
  u3_q_fault bad-sig-breakout "bad signature" build/langc --db "$u3_q_db" query find-by-signature "Nat) -> (Nat"
  u3_q_fault bad-sig-def "bad signature" build/langc --db "$u3_q_db" query find-by-signature "U64) -> (U64 := fun x => x"

  # Usage row for unknown form
  u3_q_rc=0
  build/langc --db "$u3_q_db" query no-such-form foo >"$tmp/u3-unk.out" 2>"$tmp/u3-unk.err" || u3_q_rc=$?
  u3_q_unk_err=$(head -n 1 "$tmp/u3-unk.err")
  if [ "$u3_q_rc" -ne 2 ] || [ -s "$tmp/u3-unk.out" ] || [ "$u3_q_unk_err" != "langc: USAGE: -: unknown query form 'no-such-form'" ]; then
    echo "FAIL query s10 unknown form: rc=$u3_q_rc err=[$u3_q_unk_err]"
    fail=$((fail + 1))
  fi
  u3_q_n=$((u3_q_n + 1))

  # Read-only check: shasum unchanged
  u3_q_sha2=$(shasum "$u3_q_db" | awk '{print $1}')
  if [ "$u3_q_sha1" != "$u3_q_sha2" ]; then
    echo "FAIL query s10 shasum changed: $u3_q_sha1 vs $u3_q_sha2"
    fail=$((fail + 1))
  fi
  u3_q_n=$((u3_q_n + 1))

  # EXPLAIN QUERY PLAN uses index defs_type
  if command -v sqlite3 >/dev/null 2>&1; then
    u3_q_plan=$(sqlite3 "$u3_q_db" "EXPLAIN QUERY PLAN SELECT n.name, d.hash FROM defs d CROSS JOIN names n ON n.hash = d.hash AND n.namespace = 'program' WHERE d.kind = 'term' AND d.type_hash = X'0000000000000000000000000000000000000000000000000000000000000000' ORDER BY n.name, d.hash;")
    if ! printf '%s\n' "$u3_q_plan" | rg -q -F "defs_type"; then
      echo "FAIL query s10 EXPLAIN QUERY PLAN missing defs_type: $u3_q_plan"
      fail=$((fail + 1))
    fi
    u3_q_n=$((u3_q_n + 1))
  else
    echo "FAIL query s10: no sqlite3 CLI"
    fail=$((fail + 1))
  fi
fi
echo "query s10: $u3_q_n checks"

# S10 U3: jsonin unit + stdio MCP server
if ! build/mcptool unit >"$tmp/u3-mcp-unit.out" 2>"$tmp/u3-mcp-unit.err"; then
  echo "FAIL mcp: mcptool unit failed"
  cat "$tmp/u3-mcp-unit.err"
  fail=$((fail + 1))
fi

u3_m_use() {
  u3_mu_tag=$1
  u3_mu_want=$2
  shift 2
  u3_mu_rc=0
  "$@" >"$tmp/u3-mu.out" 2>"$tmp/u3-mu.err" || u3_mu_rc=$?
  u3_mu_err=$(head -n 1 "$tmp/u3-mu.err")
  if [ "$u3_mu_rc" -ne 2 ] || [ -s "$tmp/u3-mu.out" ] || [ "$u3_mu_err" != "$u3_mu_want" ]; then
    echo "FAIL mcp usage $u3_mu_tag: rc=$u3_mu_rc err=[$u3_mu_err]"
    fail=$((fail + 1))
  fi
}
u3_m_use extra-arg "langc: USAGE: -: mcp takes no arguments" build/langc mcp extra
u3_m_use json-flag "langc: USAGE: -: --json is valid only with check" build/langc mcp --json
u3_m_use check-flag "langc: USAGE: -: --check is valid only with fmt" build/langc mcp --check
u3_m_use gov-flags "langc: USAGE: -: --model and --scorer are valid only with build --gov and amend" build/langc --model a --scorer b mcp

u3_m_rc=0
u3_m_row=$(build/mcptool serve build/langc "$u3_q_db" "$tmp/u3-mcp-missing.db" 2>"$tmp/u3-mcp-serve.err") || u3_m_rc=$?
if [ "$u3_m_rc" -ne 0 ]; then
  echo "FAIL mcp: mcptool serve rc=$u3_m_rc"
  cat "$tmp/u3-mcp-serve.err"
  fail=$((fail + 1))
fi
u3_q_sha3=$(shasum "$u3_q_db" | awk '{print $1}')
if [ -n "${u3_q_sha1:-}" ] && [ "$u3_q_sha1" != "$u3_q_sha3" ]; then
  echo "FAIL mcp: db shasum changed during serve"
  fail=$((fail + 1))
fi
if [ -n "$u3_m_row" ]; then
  echo "$u3_m_row"
else
  echo "FAIL mcp: empty mcptool summary row"
  fail=$((fail + 1))
fi

# S10 U5: MCP query output cap (16 MiB) stops early and returns isError:true.
if [ -f "$u3_q_db" ] && command -v sqlite3 >/dev/null 2>&1; then
  cp "$u3_q_db" "$tmp/u3-big.db"
  sqlite3 "$tmp/u3-big.db" "WITH RECURSIVE r(n) AS (SELECT 1 UNION ALL SELECT n+1 FROM r WHERE n < 18) INSERT INTO txlog(verb, names, repointed, new_hashes, counts) SELECT 'add', '[\"bigcap\"]', '[]', '[]', '\"' || replace(hex(zeroblob(524288)), '0', 'a') || '\"' FROM r;"
  u3_big_rc=0
  printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"query","arguments":{"form":"history","arg":"bigcap"}}}\n' \
    | build/langc --db "$tmp/u3-big.db" mcp >"$tmp/u3-big.out" 2>"$tmp/u3-big.err" || u3_big_rc=$?
  rm -f "$tmp/u3-big.db"
  if [ "$u3_big_rc" -ne 0 ] || [ -s "$tmp/u3-big.err" ] \
    || ! rg -q -F '"isError":true' "$tmp/u3-big.out" \
    || ! rg -q -F 'output too large' "$tmp/u3-big.out"; then
    echo "FAIL mcp query cap: rc=$u3_big_rc out=$(head -n 1 "$tmp/u3-big.out")"
    fail=$((fail + 1))
  fi
fi

# S10 U4: SKILL.md parity + 5 guest examples, and docs/TOKENS.md table parity.
u4_st=0
u4_sk_out=$(build/skilltool SKILL.md examples/skill 2>&1) || u4_st=$?
if [ "$u4_st" -ne 0 ] || [ "$u4_sk_out" != "skilltool: 5 program blocks equal their files" ]; then
  echo "FAIL skilltool: exit $u4_st: $u4_sk_out"
  fail=$((fail + 1))
fi
u4_sk_ok=0
for u4_n in 1 2 3 4 5; do
  u4_p="examples/skill/g${u4_n}.lang"
  u4_st=0
  u4_out=$(build/langc check "$u4_p" 2>&1) || u4_st=$?
  if [ "$u4_st" -ne 0 ]; then
    echo "FAIL skill check $u4_p: exit $u4_st: $u4_out"
    fail=$((fail + 1))
    continue
  fi
  u4_st=0
  u4_out=$(build/langc fmt --check "$u4_p" 2>&1) || u4_st=$?
  if [ "$u4_st" -ne 0 ]; then
    echo "FAIL skill fmt $u4_p: exit $u4_st: $u4_out"
    fail=$((fail + 1))
    continue
  fi
  u4_sk_ok=$((u4_sk_ok + 1))
done
if [ "$u4_sk_ok" -ne 5 ]; then
  echo "FAIL skill examples: got $u4_sk_ok of 5"
  fail=$((fail + 1))
fi
u4_sk_neg() {
  u4_sn_tag=$1
  u4_sn_want=$2
  shift 2
  u4_st=0
  "$@" >"$tmp/u4-sn.out" 2>"$tmp/u4-sn.err" || u4_st=$?
  if [ "$u4_st" -ne "$u4_sn_want" ]; then
    echo "FAIL skilltool neg $u4_sn_tag: want rc=$u4_sn_want, got rc=$u4_st"
    fail=$((fail + 1))
  fi
}
cp SKILL.md "$tmp/u4-sk-em.md"
printf '\342\200\224\n' >>"$tmp/u4-sk-em.md"
u4_sk_neg em-dash 1 build/skilltool "$tmp/u4-sk-em.md" examples/skill
cp SKILL.md "$tmp/u4-sk-en.md"
printf '\342\200\223\n' >>"$tmp/u4-sk-en.md"
u4_sk_neg en-dash 1 build/skilltool "$tmp/u4-sk-en.md" examples/skill
cp SKILL.md "$tmp/u4-sk-name.md"
sd 'name: notary-lang' 'name: wrong-name' "$tmp/u4-sk-name.md"
u4_sk_neg bad-name 1 build/skilltool "$tmp/u4-sk-name.md" examples/skill
rg -v '^description: ' SKILL.md >"$tmp/u4-sk-nodesc.md"
u4_sk_neg no-desc 1 build/skilltool "$tmp/u4-sk-nodesc.md" examples/skill
cp SKILL.md "$tmp/u4-sk-sec.md"
printf '\n## Extra\n' >>"$tmp/u4-sk-sec.md"
u4_sk_neg extra-sec 1 build/skilltool "$tmp/u4-sk-sec.md" examples/skill
mkdir -p "$tmp/u4-sk-ex"
cp examples/skill/g1.lang examples/skill/g2.lang examples/skill/g3.lang examples/skill/g4.lang examples/skill/g5.lang "$tmp/u4-sk-ex/"
printf 'def x : U64 := 0\n' >"$tmp/u4-sk-ex/g1.lang"
cp SKILL.md "$tmp/u4-sk-ex.md"
sd 'examples/skill' "$tmp/u4-sk-ex" "$tmp/u4-sk-ex.md"
u4_sk_neg block-diff 1 build/skilltool "$tmp/u4-sk-ex.md" "$tmp/u4-sk-ex"
cp SKILL.md "$tmp/u4-sk-long.md"
printf '%405s\n' '' | tr ' ' 'a' >>"$tmp/u4-sk-long.md"
u4_sk_neg long-line 1 build/skilltool "$tmp/u4-sk-long.md" examples/skill
u4_sk_neg usage 2 build/skilltool SKILL.md
echo "skill examples: $u4_sk_ok checked"

u4_tk_ok=0
for u4_t in t1-arith t2-log t3-zk t4-gate; do
  u4_p="test/tokens/${u4_t}.lang"
  u4_st=0
  u4_out=$(build/langc check "$u4_p" 2>&1) || u4_st=$?
  if [ "$u4_st" -ne 0 ]; then
    echo "FAIL tokens check $u4_p: exit $u4_st: $u4_out"
    fail=$((fail + 1))
    continue
  fi
  u4_st=0
  u4_out=$(build/langc fmt --check "$u4_p" 2>&1) || u4_st=$?
  if [ "$u4_st" -ne 0 ]; then
    echo "FAIL tokens fmt $u4_p: exit $u4_st: $u4_out"
    fail=$((fail + 1))
    continue
  fi
  u4_tk_ok=$((u4_tk_ok + 1))
done
if [ "$u4_tk_ok" -ne 4 ]; then
  echo "FAIL tokens lang check: got $u4_tk_ok of 4"
  fail=$((fail + 1))
fi
u4_st=0
u4_tk_out=$(build/toktool --verify docs/TOKENS.md test/tokens 2>&1) || u4_st=$?
if [ "$u4_st" -ne 0 ] || [ "$u4_tk_out" != "tokens: 4 tasks x 3 langs verified (0 drift)" ]; then
  echo "FAIL toktool: exit $u4_st: $u4_tk_out"
  fail=$((fail + 1))
else
  echo "$u4_tk_out"
fi
u4_tk_neg() {
  u4_tn_tag=$1
  u4_tn_want=$2
  shift 2
  u4_st=0
  "$@" >"$tmp/u4-tn.out" 2>"$tmp/u4-tn.err" || u4_st=$?
  if [ "$u4_st" -ne "$u4_tn_want" ]; then
    echo "FAIL toktool neg $u4_tn_tag: want rc=$u4_tn_want, got rc=$u4_st"
    fail=$((fail + 1))
  fi
}
cp docs/TOKENS.md "$tmp/u4-tok-drift.md"
sd '\| 73 \|' '| 74 |' "$tmp/u4-tok-drift.md"
u4_tk_neg tok-drift 1 build/toktool --verify "$tmp/u4-tok-drift.md" test/tokens
mkdir -p "$tmp/u4-tok-nonascii"
cp test/tokens/t*.lang test/tokens/t*.py test/tokens/t*.rs "$tmp/u4-tok-nonascii/"
printf '\200' >>"$tmp/u4-tok-nonascii/t1-arith.lang"
u4_tk_neg tok-nonascii 1 build/toktool "$tmp/u4-tok-nonascii"
mkdir -p "$tmp/u4-tok-nul"
cp test/tokens/t*.lang test/tokens/t*.py test/tokens/t*.rs "$tmp/u4-tok-nul/"
printf '\000' >>"$tmp/u4-tok-nul/t1-arith.lang"
u4_tk_neg tok-nul 1 build/toktool "$tmp/u4-tok-nul"
mkdir -p "$tmp/u4-tok-empty"
cp test/tokens/t*.lang test/tokens/t*.py test/tokens/t*.rs "$tmp/u4-tok-empty/"
: >"$tmp/u4-tok-empty/t1-arith.lang"
u4_tk_neg tok-empty 1 build/toktool "$tmp/u4-tok-empty"
u4_tk_neg tok-usage 2 build/toktool
mkdir -p "$tmp/u4-tok-rules"
for u4_rt in t1-arith t2-log t3-zk t4-gate; do
  for u4_re in lang py rs; do
    printf 'a\n' >"$tmp/u4-tok-rules/${u4_rt}.${u4_re}"
  done
done
printf "a1234++\n's't'm'd're've'll'S'RE abc \n  ++\n   9  " >"$tmp/u4-tok-rules/t1-arith.lang"
u4_st=0
u4_rk_row=$(build/toktool "$tmp/u4-tok-rules" | rg '^\| t1-arith \| notary \|') || u4_st=$?
if [ "$u4_st" -ne 0 ] || [ "$u4_rk_row" != "| t1-arith | notary | 21 | 47 | 4 |" ]; then
  echo "FAIL toktool rules 1..7: rc=$u4_st got=[$u4_rk_row]"
  fail=$((fail + 1))
fi

# S11 U2: langc serve (HTTP/1.1, x402 v2, verification handlers, loopback).
printf 'def serveId : U64 -> U64 := fun (x : U64) => x\n' >"$tmp/serve-fixture.lang"
s11u2_st=0
build/langc --db "$tmp/serve.db" add "$tmp/serve-fixture.lang" >"$tmp/serve-add.out" 2>&1 || s11u2_st=$?
if [ "$s11u2_st" -ne 0 ]; then
  echo "FAIL serve fixture db add: rc=$s11u2_st"
  fail=$((fail + 1))
fi
s11u2_st=0
build/servetool "$tmp/serve.db" docs/serve.example.json >"$tmp/servetool.out" 2>"$tmp/servetool.err" || s11u2_st=$?
s11u2_l1=$(awk 'NR==1{print}' "$tmp/servetool.out")
s11u2_l2=$(awk 'NR==2{print}' "$tmp/servetool.out")
s11u2_l3=$(awk 'NR==3{print}' "$tmp/servetool.out")
if [ "$s11u2_st" -ne 0 ] ||
   [ "$s11u2_l1" != "serve http: 3 free / 3 paid-402 / 20 limit checks" ] ||
   [ "$s11u2_l2" != "serve x402: 48 wire checks / 26 tool handler checks" ] ||
   [ "$s11u2_l3" != "serve loopback: 7 socket checks" ]; then
  echo "FAIL servetool: rc=$s11u2_st err=$(head -n 1 "$tmp/servetool.err")"
  fail=$((fail + 1))
else
  printf '%s\n%s\n%s\n' "$s11u2_l1" "$s11u2_l2" "$s11u2_l3"
fi

# S11 U2 CLI stdio checks (200 free + 402 paid with --config).
s11u2_st=0
printf 'GET /llms.txt HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n' | build/langc serve --stdio >"$tmp/serve-200.out" 2>"$tmp/serve-200.err" || s11u2_st=$?
if [ "$s11u2_st" -ne 0 ] || ! rg -q '^HTTP/1\.1 200 OK' "$tmp/serve-200.out" || ! rg -q '^Connection: close' "$tmp/serve-200.out" || ! rg -q '# notary-lang' "$tmp/serve-200.out"; then
  echo "FAIL serve --stdio 200: rc=$s11u2_st"
  fail=$((fail + 1))
fi
s11u2_st=0
printf 'POST /v1/check-circuit HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}' | build/langc serve --stdio --config docs/serve.example.json >"$tmp/serve-402.out" 2>"$tmp/serve-402.err" || s11u2_st=$?
if [ "$s11u2_st" -ne 0 ] || ! rg -q '^HTTP/1\.1 402 Payment Required' "$tmp/serve-402.out" || ! rg -q '^PAYMENT-REQUIRED: ' "$tmp/serve-402.out" || ! rg -q '"amount":"50000"' "$tmp/serve-402.out"; then
  echo "FAIL serve --stdio 402: rc=$s11u2_st"
  fail=$((fail + 1))
fi

# S11 U2 CLI USAGE and config fault rows (all must exit 2).
s11u2_cli_rc2() {
  s11u2_tag="$1"
  shift
  s11u2_st=0
  build/langc "$@" </dev/null >"$tmp/serve-u.out" 2>"$tmp/serve-u.err" || s11u2_st=$?
  if [ "$s11u2_st" -ne 2 ]; then
    echo "FAIL serve cli $s11u2_tag: want rc=2, got rc=$s11u2_st"
    fail=$((fail + 1))
  fi
}
s11u2_cli_rc2 no-args serve
s11u2_cli_rc2 both-modes serve --stdio --port 0
s11u2_cli_rc2 port-high serve --port 70000
s11u2_cli_rc2 port-alpha serve --port x
s11u2_cli_rc2 dup-config serve --stdio --config docs/serve.example.json --config docs/serve.example.json
s11u2_cli_rc2 missing-config serve --stdio --config "$tmp/no-such-serve-cfg.json"

# S11 U3: discovery, OpenAPI, funding, ai-donate validator + embedded serve assets.
s11u3_st=0
build/disctool . test/disc-bad >"$tmp/disctool.out" 2>"$tmp/disctool.err" || s11u3_st=$?
s11u3_line=$(awk 'NR==1{print}' "$tmp/disctool.out")
if [ "$s11u3_st" -ne 0 ] || [ "$s11u3_line" != "discovery files: 5 valid / 17 bad refused" ]; then
  echo "FAIL disctool: rc=$s11u3_st out=$s11u3_line err=$(head -n 1 "$tmp/disctool.err")"
  fail=$((fail + 1))
else
  printf '%s\n' "$s11u3_line"
fi

s11u3_asset_ok=0
s11u3_check_asset() {
  s11u3_route="$1"
  s11u3_file="$2"
  s11u3_st=0
  printf 'GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n' "$s11u3_route" | build/langc serve --stdio >"$tmp/asset.out" 2>"$tmp/asset.err" || s11u3_st=$?
  s11u3_len=$(wc -c < "$s11u3_file" | tr -d ' ')
  s11u3_cl=$(awk '/^Content-Length: /{gsub("\r",""); print $2; exit}' "$tmp/asset.out")
  if [ "$s11u3_st" -ne 0 ] || ! rg -q '^HTTP/1\.1 200 OK' "$tmp/asset.out" || [ "$s11u3_cl" != "$s11u3_len" ]; then
    echo "FAIL serve asset $s11u3_route: rc=$s11u3_st cl=$s11u3_cl want=$s11u3_len"
    fail=$((fail + 1))
    return
  fi
  if ! tail -c "$s11u3_len" "$tmp/asset.out" | cmp -s - "$s11u3_file"; then
    echo "FAIL serve asset $s11u3_route: body differs from $s11u3_file"
    fail=$((fail + 1))
    return
  fi
  s11u3_asset_ok=$((s11u3_asset_ok + 1))
}
s11u3_check_asset /openapi.yaml docs/openapi.yaml
s11u3_check_asset /llms.txt llms.txt
s11u3_check_asset /.well-known/ai-donate.json .well-known/ai-donate.json
if [ "$s11u3_asset_ok" -eq 3 ]; then
  echo "serve assets: 3 routes byte-identical"
fi

# design/DESIGN.md keeps the USER request byte-exact, so the scan skips it.
if rg -n -g '!design/DESIGN.md' '\x{2013}|\x{2014}' . >/dev/null; then
  echo "FAIL: an em-dash or en-dash is in the kit"
  fail=$((fail + 1))
fi
echo "gate: $fail failures"
[ "$fail" -eq 0 ]
