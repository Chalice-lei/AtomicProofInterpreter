# 自动化测试

[test/CMakeLists.txt](CMakeLists.txt) 注册本仓解释器、REPL、差分验证与端到端调试回归测试。编译器与 BVM 内部单元测试已统一归属上游 `AtomicProofCompiler`。运行 CTest 无需准备 [contracts/](../contracts/README.md) 下的手工示例。

## 构建与运行

在仓库根目录执行以下命令（默认链接同级 `../AtomicProofCompiler`，也可用 `-DAPC_SOURCE_DIR=/path/to/AtomicProofCompiler` 指定）。项目默认关闭 `BUILD_TESTING`。完整的脚本测试需要 Bash 和可从 `PATH` 调用的 `python3`。

```bash
cmake -S . -B build -DBUILD_TESTING=ON -DBUILD_DEBUGGER=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

用 `ctest --test-dir build -N` 查看实际注册的测试。关闭 `BUILD_DEBUGGER` 后，依赖调试信息或字节码运行器的测试会跳过。

## 套件划分

| 目录 | 测试内容 |
| --- | --- |
| `interpreter/` | AST 解释执行、交易上下文注入与多阶段 `BytecodeRunner` 链式运行 |
| `repl/` | 交互式 shell / REPL 冒烟验证 |
| `differential/` | AST 解释执行与上游编译器字节码运行的差分验证 |
| [global_constants/](global_constants/README.md) | 合约级全局常量与导入库在 AST / 字节码中的端到端验证 |
| [debugger_regression/](debugger_regression/README.md) | 通过 `utxo_Interpreter` 验证调试信息、单步执行、栈轨迹和 `debug-server` |
| `compiler_regression/` | 通过 `utxo_Interpreter` 运行的 `Verify` 与无 `else` 循环端到端回归 |

CTest 使用当前构建目录的解释器以及上游 `AtomicProofCompiler/stdlib`。
