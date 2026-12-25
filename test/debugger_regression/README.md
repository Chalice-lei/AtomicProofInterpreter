# Debugger Regression Tests

The [regression script](run_debugger_regression.sh) uses the `.ct` fixtures in this directory. It checks source mapping, stepping, runtime failures, stack traces and the JSONL debug server. Build with `BUILD_DEBUGGER=ON` and run from the repository root with Bash and Python 3.

```bash
bash test/debugger_regression/run_debugger_regression.sh

# Use an absolute path when choosing another build. The script changes directories.
APC_COMPILER="$PWD/build/bin/utxo_Interpreter" bash test/debugger_regression/run_debugger_regression.sh
```

## Manual checks

```bash
build/bin/utxo_Interpreter compile test/debugger_regression/debug_line_mapping_basic.ct -d --debug-output /tmp/apc_line_mapping.debug
build/bin/utxo_Interpreter debug test/debugger_regression/debug_line_mapping_basic.ct
build/bin/utxo_Interpreter run test/debugger_regression/debug_stack_visualizer_alt.ct test_alt_roundtrip 5 --stack-trace-output /tmp/apc_stack_trace.json
```

Check the following behavior.

- `pcToSource` and `lineToPC` should be populated in generated debug info.
- `break <line>` should resolve on an executable line.
- `bytecode` should show source line numbers beside PCs.
- `print` and `locals` should show the correct values for variables near the stack top.
- `step`, `next`, and function breakpoints should behave sensibly around private functions.
- Branch and loop body lines should remain breakable after bytecode optimization.
- Open the stack trace JSON in the AtomicProof Debugger extension for VS Code and check which values were pushed, popped or moved between the main and alt stacks.
