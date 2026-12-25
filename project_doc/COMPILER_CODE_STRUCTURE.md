# 编译与解释器代码职责划分

[项目代码走读](../doc/PROJECT_CODE_WALKTHROUGH_ZH.md)用示例说明从源码到产物的过程。以下索引按要排查的问题列出入口。

## 命令行和执行路径

[main.cpp](../main.cpp) 中的 `parseCommandLineArgs` 解析子命令和参数，`main` 初始化日志与配置，按模式分派。

| 入口 | 主要实现 | 关注点 |
|---|---|---|
| `compile` | [bytecode_pipeline.cpp](../src/compiler/bytecode_pipeline.cpp) | 编译、优化、布局和 JSON 导出，`-d` 生成调试信息 |
| `run` | [bytecode_runner.cpp](../src/interpreter/bytecode_runner.cpp) | 调用调试器核心编译源码，选择函数、压入参数，执行并记录栈变化 |
| `ast` | [frontend_pipeline.cpp](../src/compiler/frontend_pipeline.cpp)、[ast_interpreter.cpp](../src/interpreter/ast_interpreter.cpp) | 从 AST 直接求值，使用运行时变量、函数环境和交易上下文 |
| `debug` | [debugger_core.cpp](../src/debugger/core/debugger_core.cpp)、[cli_debugger.cpp](../src/debugger/interface/cli_debugger.cpp) | 调试信息、断点、单步与变量检查 |
| `debug-server` | [live_debug_server.cpp](../src/debugger/protocol/live_debug_server.cpp) | 标准输入输出上的 JSONL 调试协议 |
| `shell`、`compiler-repl` | [repl_shell.cpp](../src/repl/repl_shell.cpp)、[cell_compiler.cpp](../src/compiler_repl/cell_compiler.cpp) | 分别处理已加载合约的交互调用和逐单元编译 |

`run`、交互调试和调试服务依赖 `BUILD_DEBUGGER=ON`。[CompilerDriver](../src/compiler/compiler_driver.cpp) 为进程内执行和调试固定选择 `legacy_v1`。`compile` 通过 [ASTToBytecodePass](../src/ast_to_bytecode_pass.h) 读取 `output.bytecode_format`。两条路径都使用 `runBytecodePipeline`，导出步骤由 `exportResults` 控制。

## 编译管线

| 阶段 | 关键实现 |
|---|---|
| [LexerPass](../src/lexer_pass.h) 与 [ParserPass](../src/parser_pass.h) | 展开导入并跟踪源文件位置，生成 Token 和合约 AST。AST 解释路径也使用这两个 Pass |
| [ASTToBytecodePass](../src/ast_to_bytecode_pass.h) | 合并库，调用 [ASTToBytecodeConverter](../src/compiler/ast_to_bytecode_converter.h) 解析全局常量、检查符号、收集静态信息、预分析、折叠常量、规划生命周期并生成候选指令 |
| [BytecodePeepholePass](../src/bytecode_peephole_pass.h) | 重写局部指令，处理结构化分支尾部并同步调试位置 |
| [BytecodeFinalizePass](../src/bytecode_finalize_pass.h) | 处理可执行区对齐、填充和不可变后缀，或将对齐留到物化时执行 |
| [ExportResultsPass](../src/export_results_pass.h) | 校验产物，写出锁定脚本、ABI、解锁模板和相关信息 |

阶段间通过 [PassContext](../src/pass/pass_context.h) 和[键名常量](../src/pass/pass_context_keys.h)交换数据。`kBytecodeArtifact` 保存带类型的产物，`kBytecode` 保留兼容表示，历史键名拼作 `bytcode`。

## 字节码生成

[ASTToBytecodeVisitor](../src/compiler/ast_to_bytecode_visitor.h) 的实现集中在 [ast_to_bytecode_visitor.cpp](../src/compiler/ast_to_bytecode_visitor.cpp)。可按节点或函数名定位。

| 问题 | 从哪里开始 |
|---|---|
| 函数入口、私有函数和库函数内联 | `visit(ContractNode&)`、`visit(FunctionNode&)`、`m_privateFunctions` |
| 分支合流、静态循环、作用域清理 | `visit(IfNode&)`、`visit(ForNode&)`、`visit(BlockNode&)` |
| 声明、重绑定和栈位置 | `visit(VarDeclNode&)`、`visit(AssignNode&)`、`emitCopyAssignment`、`emitRoll`、`emitPick` |
| 内置调用及返回值 | `processGenericFunctionCall`、`visit(ExprStmtNode&)`、`visit(ReturnNode&)` |

修改值的绑定或栈布局时，同时检查[预分析](PRE_ANALYSIS_VISITOR_GUIDE.md)、[栈管理](STACK_MANAGEMENT_MECHANISM.md)和[优化](BYTECODE_OPTIMIZATION_OPPORTUNITIES.md)。修改运行语义时，分别核对 [AST 内置函数](../src/interpreter/builtin_runtime.cpp)与 [BVM 模拟器](../src/debugger/vm/bvm_simulator.cpp)。

## 构建与验证

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DBUILD_DEBUGGER=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

定位执行差异可单跑 `ast-bytecode-differential`。定位调试映射问题可单跑 `debugger-regression`。条件编译与本地依赖见[本地 JSON 配置](local_json_setup.md)。
