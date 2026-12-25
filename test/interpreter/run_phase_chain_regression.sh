#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
REPO_ROOT=$(cd "$SCRIPT_DIR/../.." && pwd)
COMPILER=${APC_COMPILER:-"$REPO_ROOT/build/bin/utxo_Interpreter"}
export APC_STDLIB_PATH=${APC_STDLIB_PATH:-"$REPO_ROOT/../AtomicProofCompiler/stdlib"}

if [[ ! -x "$COMPILER" ]]; then
    echo "Interpreter not found or not executable: $COMPILER" >&2
    exit 1
fi

TMP_DIR=$(mktemp -d)
trap 'rm -rf "$TMP_DIR"' EXIT

HANDOFF_DIR="$REPO_ROOT/test/compiler_regression"

cp "$HANDOFF_DIR/public_function_alt_handoff.ct" "$TMP_DIR/"
(
    cd "$TMP_DIR"
    "$COMPILER" compile public_function_alt_handoff.ct \
        >compile.out 2>compile.err
)
OUTPUT="$TMP_DIR/public_function_alt_handoff.json"
if [[ ! -s "$OUTPUT" ]] || ! grep -q 'OP_FROMALTSTACK' "$OUTPUT"; then
    echo "Expected OP_FROMALTSTACK in public-function alt handoff output" >&2
    exit 1
fi

phase_output="$TMP_DIR/public-handoff-run.out"
"$COMPILER" run "$HANDOFF_DIR/public_function_alt_handoff.ct" \
    stage_one,stage_two 7 >"$phase_output" 2>&1
grep -q "status: finished" "$phase_output"
grep -q "int=7" "$phase_output"

phase_args_output="$TMP_DIR/public-handoff-args-run.out"
"$COMPILER" run \
    "$HANDOFF_DIR/public_function_alt_handoff_args.ct" \
    stage_one,stage_two 7 5 >"$phase_args_output" 2>&1
grep -q "status: finished" "$phase_args_output"
grep -q "int=12" "$phase_args_output"

standalone_output="$TMP_DIR/public-handoff-standalone.out"
set +e
"$COMPILER" run "$HANDOFF_DIR/public_function_alt_handoff.ct" stage_two \
    >"$standalone_output" 2>&1
standalone_rc=$?
set -e
if (( standalone_rc == 0 )) ||
   ! grep -q "缺少前置阶段留下的栈状态" "$standalone_output"; then
    echo "Standalone dependent phase did not report missing phase state" >&2
    sed -n '1,120p' "$standalone_output" >&2 || true
    exit 1
fi

cp "$HANDOFF_DIR/price_oracle.ct" "$TMP_DIR/"
(
    cd "$TMP_DIR"
    "$COMPILER" --asa compile price_oracle.ct \
        >price-oracle.out 2>price-oracle.err
)
python3 - "$TMP_DIR/price_oracle.json" <<'PY'
import json
import sys

with open(sys.argv[1], "r", encoding="utf-8") as f:
    tokens = json.load(f)["lock"]["asm"].split()

last_return = max(i for i, token in enumerate(tokens) if token == "OP_RETURN")
assert "<self.oracleKeyHash20>" in tokens[last_return + 1:], tokens[-20:]
PY

echo "Phase-chain runner regression tests passed."
