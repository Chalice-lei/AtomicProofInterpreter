# 自动化测试

[test/CMakeLists.txt](CMakeLists.txt) 集中注册 C++ 单元测试、解释器自测和回归脚本。用例从所在套件读取输入文件，或在临时目录生成合约。运行 CTest 无需准备 [contracts/](../contracts/README.md) 下的手工示例。

## 构建与运行

在仓库根目录执行以下命令。项目默认关闭 `BUILD_TESTING`。完整的脚本测试需要 Bash、可从 `PATH` 调用的 `python3` 和 `realpath`。

```bash
cmake -S . -B build -DBUILD_TESTING=ON -DBUILD_DEBUGGER=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

用 `ctest --test-dir build -N` 查看实际注册的测试。关闭 `BUILD_DEBUGGER` 后，依赖调试信息或字节码运行器的测试会跳过。配置时找不到 Bash 或 Python 3，CMake 会提示并跳过依赖该工具的脚本。

## 选择套件

| 目录 | 测试内容 |
| --- | --- |
| `parser/`、`bytecode/` | 语法解析、字节码生成、优化和物化 |
| `compiler_regression/` | 编译流程、所有权、内建函数、作用域和栈安全 |
| [global_constants/](global_constants/README.md) | 合约级全局常量与导入库 |
| `interpreter/`、`repl/`、`differential/` | AST 解释执行、交互式会话和 AST 与字节码差分 |
| [debugger_regression/](debugger_regression/README.md)、`debugger_public_regression/` | 调试信息、单步执行、栈轨迹和调试服务 |

例如，用下面的命令分别运行 AST 相关测试和从编译器同步的两组回归。

```bash
ctest --test-dir build -R '^ast-' --output-on-failure
ctest --test-dir build -R '^(compiler|ownership)-sync-regression$' --output-on-failure
```

CTest 使用当前构建目录的解释器。两组同步回归经 [compiler_cli_compat.sh](compiler_regression/compiler_cli_compat.sh) 调用 `utxo_Interpreter compile`，无需单独构建编译器。
