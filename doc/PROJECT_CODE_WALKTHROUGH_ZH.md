# AtomicProof Interpreter 项目代码走读

同一份 `.ct` 合约可以编译为脚本，也可以由 AST 解释器直接执行。本文用仓库自带的一个三参数函数，追踪源文件、抽象语法树（AST）、字节码、调试信息和运行时栈之间的关系。读完示例再看[代码结构索引](../project_doc/COMPILER_CODE_STRUCTURE.md)，便于按模块定位源码。

## 一、构建并跑通一个例子

### 1. 构建入口

从仓库根目录执行。以下命令假定使用 Bash 和单配置生成器。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DBUILD_DEBUGGER=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/bin/utxo_Interpreter --help
```

[CMakeLists.txt](../CMakeLists.txt) 定义了 CMake 项目 `utxo_interpreter`，要求 CMake 3.28 及以上和 C++20。单配置构建默认采用 Release，上面的命令显式选择 Debug，便于复核编译日志。静态库 `apc_core` 包含编译器、解释器、两个 REPL 及启用的调试器组件。`main.cpp` 链接该库生成 `utxo_Interpreter`。

- `BUILD_TESTING` 默认关闭，开启后由 [test/CMakeLists.txt](../test/CMakeLists.txt) 注册[自动化测试](../test/README.md)。教程和手工示例见 [contracts/](../contracts/README.md)。
- `BUILD_DEBUGGER` 默认开启，定义 `ENABLE_DEBUGGER`，引入线程支持、BVM 模拟器和 `BytecodeRunner`。`run`、交互调试、JSONL 调试和调试信息导出需要这些组件。关闭后仍可编译普通合约和执行 `ast`。
- 默认通过 CMake 获取 `nlohmann/json`。离线构建见[本地 JSON 依赖配置](../project_doc/local_json_setup.md)。检测到 readline 时，`shell` 可使用它读取交互输入。

### 2. 在独立目录里生成文件

示例来自 [debug_line_mapping_basic.ct](../test/debugger_regression/debug_line_mapping_basic.ct)。原文件的前五行是注释，下面保留函数主体，后文的行号均对应原文件。

```python
Contract DebugLineMappingBasic:
    def test_line_mapping(a: int, b: int, c: int):
        first: int = a + b
        second: int = first + c
        third: int = second + 1
        Return(third)
```

从仓库根目录设置变量，再进入临时目录。后续命令沿用这个终端。这样编译生成的 JSON、调试信息和日志都写到独立目录，还可以单独测试工作目录中的 `user_preferences.json`。

```bash
repo="$PWD"
cli="$repo/build/bin/utxo_Interpreter"
src="$repo/test/debugger_regression/debug_line_mapping_basic.ct"
export APC_STDLIB_PATH="$repo/stdlib"
work=$(mktemp -d)
cd "$work"

"$cli" -l warning compile "$src" -d --debug-output mapping.debug
"$cli" run "$src" test_line_mapping 2 3 4 --stack-trace-output stack_trace.json
"$cli" ast "$src" test_line_mapping 2 3 4
```

三个命令分别回答三个问题。

| 入口 | 查看位置 | 本例结果 |
| --- | --- | --- |
| `compile` | `debug_line_mapping_basic.json`、`mapping.debug` | 公开函数、解锁参数模板、锁定脚本和源码位置 |
| `run` | 终端的主栈、副栈及 `stack_trace.json` | 执行 6 条指令，主栈只剩 `0x0a`，副栈为空 |
| `ast` | 终端的 `Return values` | 返回一个整数 `10`，即 `(2 + 3) + 4 + 1` |

三个入口各自读取源码。`run` 在内存中重新编译，`ast` 直接遍历语法树，因此可以独立运行。调整 `compile` 的 JSON 导出格式不会改变 `run` 使用的指令格式。

## 二、从命令行跟踪分发

先读 [main.cpp](../main.cpp) 中的 `parseCommandLineArgs` 和 `main`。前者选择子命令、收集位置参数、检查互斥选项与文件扩展名。后者初始化日志和 `ConfigManager`，再按入口分发。`-l` 可显式指定日志级别。默认值由 `NDEBUG` 决定，定义它时为 `warning`，否则为 `debug`。

```text
main
├─ test runtime / test ast → 运行内部自测
├─ shell                   → runReplShell
├─ compiler-repl           → ReplFrontend::run
└─ readSourceFile
   ├─ compile              → runBytecodePipeline → ExportResultsPass
   ├─ ast                  → compileFrontendToAst → ASTInterpreter::run
   ├─ run                  → BytecodeRunner::runSource
   ├─ debug                → startDebugger
   └─ debug-server         → runLiveDebugServer
```

`readSourceFile` 检查路径、文件类型和大小，再按二进制模式读取源码。**零字节文件会提前返回退出码 0，跳过编译。** 自动化检查应在新目录中同时验证退出码、预期 JSON 文件及关键字段，避免把旧文件误当作本次输出。

### 三个常用的编程接口

| 接口 | 调用场景 | 返回内容 |
| --- | --- | --- |
| [apc_compiler::runBytecodePipeline](../src/compiler/bytecode_pipeline.cpp) | 命令行 `compile`，以及进程内编译驱动 | `PassContext`，默认启用导出 |
| [apc::CompilerDriver::compileSource](../src/compiler/compiler_driver.cpp) | 调试器、字节码运行器、编译器 REPL | `CompilerResult`，包含指令、ABI、JSON 数据和可选调试信息，默认关闭文件导出 |
| [apc_frontend::compileFrontendToAst](../src/compiler/frontend_pipeline.cpp) | `ast` 和 `shell` | `FrontendResult`，包含 AST、前端上下文和错误信息 |

`run`、`debug` 和 `debug-server` 共用 [DebuggerCore::compileSource](../src/debugger/core/debugger_core.cpp)。它通过 `CompilerDriver` 开启内存调试信息，再将最终十六进制脚本解码为指令，校验 PC 与调试映射。带有未绑定占位符的模板可能成功导出，却无法通过这一阶段的纯十六进制校验。

## 三、跟踪前端和编译流水线

### 1. Pass 怎样串联

[bytecode_pipeline.cpp](../src/compiler/bytecode_pipeline.cpp) 构建共享上下文，注册、启用 Pass。[PassManager::run](../src/pass/pass_manager.cpp) 实例化已启用的 Pass，按 `getDependencies()` 排序，依次调用 `initialize`、`execute`、`finalize`。依赖缺失或形成环路时，先查看 `resolveDependencies`。

| 顺序 | 入口 | 数据变化 |
| --- | --- | --- |
| 1 | [LexerPass](../src/lexer_pass.h) | 展开导入，生成 Token 和源码行映射 |
| 2 | [ParserPass](../src/parser_pass.h) | 根据 Token 构造 `ContractNode`，回填原文件位置 |
| 3 | [ASTToBytecodePass](../src/ast_to_bytecode_pass.h) | 合并库，执行静态分析和代码生成，记录指令、ABI、占位符及可选调试信息 |
| 4 | [BytecodePeepholePass](../src/bytecode_peephole_pass.h) | 改写局部指令和结构化分支，更新指令来源及调试映射 |
| 5 | [BytecodeFinalizePass](../src/bytecode_finalize_pass.h) | 处理可执行区布局、填充和最终调试信息，或记下延迟对齐要求 |
| 6 | [ExportResultsPass](../src/export_results_pass.h) | `exportResults` 开启时生成 JSON 文件 |

[PassContext](../src/pass/pass_context.h) 用字符串和 C++ 类型共同定位共享对象。`get<T>` 找不到匹配项会抛异常，`tryGet<T>` 返回空指针。调试时优先查 [pass_context_keys.h](../src/pass/pass_context_keys.h) 中的常量，尤其注意兼容字段的拼写。

| 键 | 本例内容或类型 |
| --- | --- |
| `kSourceFilePath`、`kSourceCode` | 源文件路径及完整源码 |
| `kCodeFileName` | 去掉目录和扩展名的 `debug_line_mapping_basic` |
| `kTokens`、`kSourceMap`、`kAst` | `std::vector<Token>`、`SourceMap`、`ContractNode` |
| `kBytecode` | 字符串键实际为 `bytcode`，值为锁定指令序列与解锁模板表组成的 `BytecodeOutput` |
| `kBytecodeArtifact` | `tbc::BytecodeArtifact`，包含带类型的指令、布局、解锁模板和构造参数模式 |
| `kAbi`、`kUnlock`、`kAllFunctions` | 分别保存公开函数、解锁模板和完整函数列表 |
| `kDebugInfo` | 开启调试信息生成时保存的 `DebugInfo` |

### 2. 源码如何变成 AST

[ImportResolver::resolveWithMap](../src/lexer/import_resolver.cpp) 递归展开 `import`，保留原文件内容和映射。`import "./utils.ct"` 按当前源文件所在目录解析。`import std.p2pkh` 将模块名转换成 `std/p2pkh.ct`，再在标准库根目录中查找。根目录的选择顺序如下。

1. 环境变量 `APC_STDLIB_PATH`。
2. 工作目录 `user_preferences.json` 中的 `paths.stdlib`。
3. 可执行文件附近的安装、便携和开发目录，详见 `findStdlibRoot`。
4. 编译时设置的 `APC_DEFAULT_STDLIB_PATH`。
5. 当前工作目录下的 `stdlib`。

这里先选定存在的根目录，再查找具体模块。高优先级目录存在但缺少模块时，先检查它的内容。库函数和合约之间的参数约定见[模板库系统](../project_doc/LIBRARY_TEMPLATE_SYSTEM.md)。

[Lexer::tokenize](../src/lexer/lexer.cpp) 把关键字、标识符、字面量、运算符和缩进转换成 Token。[Parser::parseContract](../src/parser/parser.cpp) 先收集库块，再读取合约。沿着 `parseFunction`、`parseBlock`、`parseStatement`、`parseExpression` 进入示例的第一条加法。节点定义在 [ast.h](../src/ast/ast.h)。

```text
ContractNode(DebugLineMappingBasic)
└─ FunctionNode(test_line_mapping, a:int, b:int, c:int)
   └─ BlockNode
      ├─ VarDeclNode(first:int,  OpNode(a + b))
      ├─ VarDeclNode(second:int, OpNode(first + c))
      ├─ VarDeclNode(third:int,  OpNode(second + 1))
      └─ ReturnNode(third, isValueReturn=false)
```

`ParserPass` 调用 [applySourceMap](../src/ast/source_location_mapper.h) 将展开后的行号还原到源文件。若库内报错位置或断点行号不对，可从 [SourceMap](../src/source/source_map.h) 开始，依次查看映射、AST 节点位置和最终调试信息。

### 3. 库、常量、所有权与代码生成

字节码路径在 `ASTToBytecodePass` 中调用 [LibraryMerger::mergeIntoContract](../src/compiler/library_merger.cpp)。随后进入 [ASTToBytecodeConverter::convert](../src/compiler/ast_to_bytecode_converter.h)，按以下顺序处理合约。

1. [GlobalConstantResolver](../src/compiler/global_constant_resolver.cpp) 校验并替换全局标量常量引用。合约的库成员已经合并，也可以读取这些常量。
2. [CollectSymbolsVisitor](../src/compiler/collect_symbols_visitor.cpp) 检查名称冲突，收集结构体定义。[StaticInfoVisitor](../src/compiler/static_info_visitor.cpp) 生成公开 ABI、构造参数、结构体及函数元数据。
3. [PreAnalysisVisitor](../src/compiler/pre_analysis_visitor.cpp) 检查变量使用、所有权消费、分支和循环约束。运行时值重复用于消耗型运算时，要在第一次消费前对需要保留的值使用 `.Clone()`。见[预分析指南](../project_doc/PRE_ANALYSIS_VISITOR_GUIDE.md)。
4. [ConstantFolder](../src/compiler/constant_folder.cpp) 折叠可静态求值的表达式。本例的 `second` 依赖入参，因此 `second + 1` 保留到代码生成阶段。
5. [ast_lifetime_planner.cpp](../src/compiler/ast_lifetime_planner.cpp) 和 [value_lifetime_analysis.cpp](../src/compiler/value_lifetime_analysis.cpp) 分析值的生命周期，提供清理建议。有实际清理时，转换器还会生成一份基准结果。只有解锁模板和符号项一致、可比较的编码字节数严格减少时，才采用该优化。
6. [ASTToBytecodeVisitor](../src/compiler/ast_to_bytecode_visitor.cpp) 访问函数和语句，由 [BytecodeGenerator](../src/bytecode/bytecode_generator.cpp) 发出指令。公开函数的参数形成解锁模板，本例为 `<a><b><c>`。私有函数和库函数在调用点由 `privateFunctionResolution` 展开。

`ast` 和 `shell` 使用的前端只注册前两个 Pass，再合并库和解析全局常量。它们不会继续执行上述字节码预分析、优化或导出。比较两条执行路径时，应同时确认能否编译，以及解释器是否支持其中用到的内置函数。

### 4. 在代码生成器中追踪变量

[Scope](../src/bytecode/scope.h) 管理当前作用域，[SymbolTable](../src/bytecode/symtab.h) 记录变量及其主栈、副栈和编译期固定值位置。普通赋值可以只改变名称与槽位的绑定。需要复制或搬动运行时值时，访问器可调用 [StackPermutationPlanner](../src/bytecode/stack_permutation_planner.cpp) 选择栈操作序列。

| 想追踪的行为 | 建议设置断点的位置 |
| --- | --- |
| 参数如何进入栈、如何生成 `unlock` | `visit(FunctionNode&)`、`emitUnlock`、`emitUnlockName` |
| 表达式和赋值如何影响栈位置 | `visit(OpNode&)`、`visit(VarDeclNode&)`、`visit(AssignNode&)` |
| 运行时分支怎样汇合 | `materializeBranchSymbols` 整理分支赋值，`validateBranchMerge` 比较栈布局 |
| 循环边界怎样求值 | [static_integer_evaluator.cpp](../src/compiler/static_integer_evaluator.cpp)、[range_plan.cpp](../src/compiler/range_plan.cpp)、`visit(ForNode&)` |
| 返回结果是否保留 | `visit(ReturnNode&)` 区分小写 `return` 和生成 `OP_RETURN` 的大写 `Return` |

默认会检查子作用域中的 `SetAlt` 和 `SetMain`。`--asa` 会放宽这项检查，排查时先确认各路径的栈布局。细节见[栈管理机制](../project_doc/STACK_MANAGEMENT_MECHANISM.md)。

## 四、从指令到最终 JSON

### 1. 对照运行轨迹理解优化

打开第一节生成的 `stack_trace.json`。`steps` 中每一步都有 `pc`、`instruction`、`mainStack`、`altStack` 和 `effects`。`stackOrder` 是 `bottom-to-top`，数组最后一个元素在栈顶。以下是本例对应的完整执行过程。

| PC | 源码行 | 指令 | 执行后的主栈 | 含义 |
| ---: | ---: | --- | --- | --- |
| 起点 | 7 | 参数入栈 | `[2, 3, 4]` | 按声明顺序放入 `a, b, c` |
| 0 | 8 | `OP_ROT` | `[3, 4, 2]` | 把 `a` 转到栈顶 |
| 1 | 8 | `OP_ROT` | `[4, 2, 3]` | 把 `b` 转到栈顶 |
| 2 | 8 | `OP_ADD` | `[4, 5]` | `first = a + b` |
| 3 | 9 | `OP_ADD` | `[9]` | `second = first + c` |
| 4 | 10 | `OP_1ADD` | `[10]` | 访问器将 `second + 1` 生成为一条指令 |
| 5 | 11 | `OP_RETURN` | `[10]` | 当前模拟器结束顶层执行 |

PC 是指令序号。包含多字节 PUSH 时，PC 和字节偏移会不同。要追踪某个栈元素经过调换、复制和消费的过程，可以用 `elementId` 关联 `steps` 与 `lifecycle.elements`。

### 2. 优化、布局与调试位置

[bytecode_ir.h](../src/bytecode/bytecode_ir.h) 中的 `BytecodeInstruction` 带有标识、指令内容、脚本区域和来源记录。区域包括 `Executable`、`Padding` 和 `ImmutableSuffix`。这有助于区分可执行指令与尾部状态数据，即使两者恰好包含相同的字节。

`BytecodePeepholePass` 执行局部改写，还可交给 [StructuredIfTailOptimizer](../src/bytecode/structured_if_tail_optimizer.cpp) 处理条件分支的公共尾部。指令合并或删除后，查看来源记录、PC 映射和变量可用范围是否同步更新。

默认的 `legacy_v1` 路径在可执行区以 `OP_RETURN` 结束时进行 64 字节对齐。设包含该指令的可执行字节数为 `n`，填充长度为 `(64 - n % 64) % 64`。填充位于 `OP_RETURN` 与不可变后缀之间。已有对齐时无需补字节，差一个字节时补 `00`，其余情况写入长度前缀和相应数量的 `ff` 数据字节。没有末尾 `OP_RETURN` 时跳过这项填充。

本例前六字节为 `7b7b93938b6a`，随后是 `39` 和 57 个 `ff`，总长度为 64 字节。`run` 显示的函数范围是 `[0, 6)`，调试映射只覆盖六条执行指令。反汇编中还能看到填充对应的第七项。

### 3. 区分具体脚本与待绑定模板

`ExportResultsPass` 默认在工作目录写入 `<源文件名去掉扩展名>.json`。除了 `lock`，还可查看 `metadata`、`structs`、`abi`、`unlock`、`constructorParams` 和 `functions`。空列表可能省略。对照示例时，`abi[0].name` 应为 `test_line_mapping`，`unlock.test_line_mapping` 应为 `<a><b><c>`。

| 导出格式 | 具体脚本 | 含 `self` 占位符的脚本 |
| --- | --- | --- |
| `legacy_v1` | `lock.asm` 和 `lock.hex` | `lock.hex` 可能包含文本占位符。位于最终 `OP_RETURN` 前的占位符需要已知长度以计算布局 |
| `canonical_v2` | `lock.format`、`lock.alignment`、空的 `lock.relocations`，以及物化后的 `asm` 和 `hex` | 输出 `lock.template` 和 `lock.relocations`，等待调用方按标签提供实际字节 |

可以在独立的子目录复现第二种格式，保持第一节的默认配置和结果不变。

```bash
(
  cd "$(mktemp -d "$work/canonical.XXXXXXXX")" || exit 1
  printf '%s\n' '{"output":{"bytecode_format":"canonical_v2"}}' > user_preferences.json
  "$cli" -l error compile "$src"
  "$cli" -l error compile "$repo/test/interpreter/ast_builtin_self.ct"
  cat debug_line_mapping_basic.json ast_builtin_self.json
)
```

第二份 JSON 的重定位项包含 `label: self.pubKeyHash`，`expectedPayloadSize` 为 `null`。在该格式中，`BytecodeFinalizePass` 记录对齐要求，[BytecodeMaterializer](../src/bytecode/bytecode_materializer.cpp) 在编码实际值后计算填充。当前 64 字节对齐要求可执行区以 `OP_RETURN` 结束，缺少该边界会导致物化或模板校验失败。进程内的 `CompilerDriver` 固定使用 `legacy_v1`。

## 五、比较两条执行路径

### 1. 字节码运行器

[BytecodeRunner::runSource](../src/interpreter/bytecode_runner.cpp) 取得调试编译结果后，创建 [BVMSimulator](../src/debugger/vm/bvm_simulator.cpp)，根据函数调试信息限定执行区间，解析栈参数，按需加载交易上下文，最后调用 `vm->run()`。状态、执行统计、主栈和副栈由 `printBytecodeRunResult` 输出。

- [function_selection.cpp](../src/interpreter/function_selection.cpp) 负责选择入口。省略函数名时优先选第一个公开函数。要传位置参数，先写明函数名。
- [parameter_schema.h](../src/interpreter/parameter_schema.h) 和 [stack_argument.cpp](../src/debugger/vm/stack_argument.cpp) 将参数描述和命令行输入转换为栈元素。缺少参数时运行器会警告并使用默认值，参数过多会报 `argument_error`。
- `--txfile` 由 [transaction_data_loader.cpp](../src/debugger/vm/transaction_data_loader.cpp) 读取。若请求生成轨迹，[stack_trace.cpp](../src/debugger/vm/stack_trace.cpp) 记录执行步骤，写文件失败时检查 `trace_write_error`。

多个公开函数可以按源码顺序形成连续执行区间，保留前一阶段留下的副栈值。命令行按阶段顺序给参数，运行器按阶段逆序压入各组参数，每组内部仍保持声明顺序。

```bash
"$cli" run "$repo/test/compiler_regression/public_function_alt_handoff_args.ct" \
  stage_one,stage_two 7 5
```

[该合约](../test/compiler_regression/public_function_alt_handoff_args.ct) 的第一阶段把 `7` 送入副栈，第二阶段取回并加上 `5`，最终得到 `12`。对[依赖前置状态的另一份用例](../test/compiler_regression/public_function_alt_handoff.ct) 单独执行第二阶段，预期失败并返回 `phase_state_required`。

```bash
"$cli" run "$repo/test/compiler_regression/public_function_alt_handoff.ct" stage_two
```

### 2. AST 解释器和交易字段

`main.cpp` 调用 [transaction_context.cpp](../src/interpreter/transaction_context.cpp) 读取交易文件，再追加命令行传入的 `--param`、`--self` 和 `--bvm` 字段。[runtime_argument.cpp](../src/interpreter/runtime_argument.cpp) 解析路径，构造函数所需的运行时参数。以下两次执行演示了字段覆盖。

```bash
txsrc="$repo/test/interpreter/ast_tx_context.ct"
txfile="$repo/test/interpreter/ast_tx_context.json"
"$cli" ast "$txsrc" main --txfile "$txfile"
"$cli" ast "$txsrc" main --txfile "$txfile" --param 'pretx.Outputs[1].Value=0x07000000'
"$cli" ast "$repo/test/interpreter/ast_nested_self.ct" main --self config.key=0x0102
```

[交易示例](../test/interpreter/ast_tx_context.ct) 先检查解锁输入和脚本长度，再把前一笔交易的输出值与解锁输入中的第三个字节相加。[示例数据](../test/interpreter/ast_tx_context.json) 给出 `42 + 3 = 45`，覆盖输出值后得到 `7 + 3 = 10`。第三条命令读取嵌套的 `self.config.key`，返回字节数 `2`。

沿着 [ASTInterpreter::run](../src/interpreter/ast_interpreter.cpp) 查看 `callFunction`、`execBlock`、`execStmt` 与 `evalExpr`。[RuntimeContext](../src/interpreter/runtime_context.h) 登记合约成员和内置对象，[Environment](../src/interpreter/environment.h) 管理作用域，[RuntimeValue](../src/interpreter/runtime_value.h) 表示整数、字节串、数组和结构体等值。传入逗号分隔的函数名时，解释器依次调用各函数，位置参数只分配给首个函数。

### 3. 结果不同先检查什么

- **返回语句**。AST 的 `execReturn` 要求小写 `return` 后面是现有变量或变量列表。需要返回计算结果时可先赋值，再写 `return result`。大写 `Return` 在编译字节码时还会生成 `OP_RETURN`。
- **内置函数**。编译侧查 [bytecode_operation_functions.h](../src/bytecode/bytecode_operation_functions.h) 和 [bytecode_builtin_function.h](../src/bytecode/bytecode_builtin_function.h)，解释侧查 [builtin_runtime.cpp](../src/interpreter/builtin_runtime.cpp) 和 `ASTInterpreter::evalCall`。参见[内置函数](BUILTIN_FUNCTION_DOC.md)和[内置对象](BUILTIN_OBJECT_DOC.md)。
- **验签结果**。AST 的验签函数读取配置的测试结果。非交互式 `run` 在未配置验签回调时会在执行 `OP_CHECKSIG` 时拒绝默认通过。交互式模拟器的 `op_checksig` 在没有回调时默认成功。调试会话成功不能证明签名有效。

## 六、调试同一份源码

### 1. 调试文件与交互调试

`compile -d` 默认写入 `<stem>.debug`。`--debug-output` 会指定路径并启用调试信息。打开第一节的 `mapping.debug`，核对以下几处。

- `lineToPC["8"]` 对应 `[0, 1, 2]`，同一行可产生多条指令。
- `pcToSource["3"]` 指向第 9 行。`functions` 中函数的 `startPC` 为 0，`endPC` 为 6。
- `instructions` 中的 `origins` 保存来源，`scopes` 和 `variables` 记录作用域与变量可用区间。相关实现见 [debug_info.cpp](../src/debugger/info/debug_info.cpp)。

```bash
"$cli" debug "$src"
```

选择中文、函数编号 `1`，依次输入 `2`、`3`、`4`。在调试提示符下逐行输入以下命令。

```text
break 9
run
stack
next
quit
```

断点在 PC 3 命中，此时第二次加法还未执行。`stack` 按栈顶到栈底显示 `0x05`、`0x04`，与 JSON 数组的顺序相反。`next` 后来到 PC 4。若要读实现，先看 `main.cpp` 中的 `startDebugger` 和 `promptForFunctionParameters`，再看 [CLIDebugger](../src/debugger/interface/cli_debugger.cpp)、[BreakpointManager](../src/debugger/breakpoint/breakpoint_manager.cpp) 和 [VariableInspector](../src/debugger/inspector/variable_inspector.cpp)。

### 2. JSONL 调试服务

[runLiveDebugServer](../src/debugger/protocol/live_debug_server.cpp) 通过标准输入和标准输出交换逐行 JSON。下面的会话先获取快照，再单步执行并断开。

```bash
"$cli" debug-server "$src" test_line_mapping 2 3 4 <<'JSONL'
{"seq":1,"command":"initialize"}
{"seq":2,"command":"snapshot"}
{"seq":3,"command":"next"}
{"seq":4,"command":"disconnect"}
JSONL
```

成功初始化时，服务先发出 `ready` 事件。响应中的 `request_seq` 对应请求的 `seq`，事件单独发送。本例中 `next` 后出现 `stopped`，断开后出现 `terminated`。接入客户端时区分响应和事件，尤其是 `continue` 触发的异步执行。协议实现还处理 `setBreakpoints`、`pause`、`stackTrace`、`variables` 和 `evaluate` 等请求。

## 七、两个 REPL 怎样维护会话

### 1. `shell` 维护 AST 执行环境

```bash
"$cli" shell "$repo/test/repl/repl_load.ct" <<'INPUT'
double(6)
%who
exit
INPUT
```

[repl_shell.cpp](../src/repl/repl_shell.cpp) 处理命令和多行输入。[apc_repl::ReplSession](../src/repl/repl_session.cpp) 将定义和语句包装为能被前端解析的源码。定义合并进会话合约，语句交给 `ASTInterpreter::executeReplBlock`。本例加载已有的 `double`，输出 `12`，`%who` 列出该函数。

### 2. `compiler-repl` 编译输入单元

```bash
"$cli" compiler-repl <<'INPUT'
1 + 2
%bytecode
%who
exit
INPUT
```

[ReplFrontend](../src/compiler_repl/repl_frontend.cpp) 把输入交给 [CellCompiler::executeCell](../src/compiler_repl/cell_compiler.cpp)。对于语句或表达式，先编译已有会话，再编译含新输入的合约，比较两者来定位待执行的指令范围。语句可更新会话双栈，表达式结果记入输出历史。本例得到 `3`，`%bytecode` 会显示 `OP_3`、`OP_RETURN` 和填充。

[MagicCommands](../src/compiler_repl/magic_commands.cpp) 实现 `%compile`、`%bytecode`、`%debug` 等命令。两个 REPL 的 `%run` 作用不同。`shell` 将文件中的合约加载到会话，`compiler-repl` 则编译并执行文件。

## 八、沿错误路径选择回归测试

先复现一次所有权错误。下列命令预期以非零状态退出。

```bash
"$cli" -l error compile "$repo/test/compiler_regression/ownership/copy_from_consumed.ct"
```

第 3 行 `Sha256(source)` 消耗了 `source`，第 4 行再次读取时触发 `has been consumed`。从 [PreAnalysisVisitor](../src/compiler/pre_analysis_visitor.cpp) 跟踪变量状态，再看 [ErrorManager](../src/error/error_manager.cpp) 怎样结合源码上下文展示诊断。需要保留 `source` 时，首次调用应使用 `Sha256(source.Clone())`。类似例子见[语法示例](GRAMMAR_EXAMPLES.md)。

回到仓库根目录，可按问题运行对应的测试组。以下采用开头启用了测试与调试器的构建。

```bash
cd "$repo"
./build/bin/utxo_Interpreter test runtime
./build/bin/utxo_Interpreter test ast
ctest --test-dir build -N
ctest --test-dir build --output-on-failure -R 'debug-info|debugger|ast-bytecode'
```

| 现象 | 优先查阅 | CTest 名称或匹配片段 |
| --- | --- | --- |
| 字段类型或索引位置错误 | `Parser::parseStructFieldType`、`parsePostfixExpression` | `parser-compound-type`、`parser-index-location` |
| 常量、范围或分支分析异常 | `GlobalConstantResolver`、`RangePlan`、分支合并 | `global-constant-regression`、`range-noelse-regression`、`if-lowering-state` |
| 变量被重复消费或副栈状态错误 | `PreAnalysisVisitor`、`Scope`、`SymbolTable` | `ownership`、`stack-safety-regression`、`symbol-table-state` |
| 脚本大小、模板或对齐变化 | 指令改写、布局、物化及导出 | `bytecode-peephole-pass`、`bytecode-finalize-pass`、`bytecode-materializer`、`export-results-pass` |
| 调试行号漂移、变量不可见 | `SourceMap`、`DebugInfo`、断点和检查器 | `debug-info`、`debugger-regression` |
| AST、字节码或会话结果不同 | 运行时参数、函数选择、内置函数与栈轨迹 | `ast-regression`、`ast-bytecode-differential`、`repl-smoke` |

语言规则可对照[语法规范](GRAMMAR_SPECIFICATION.md)。希望继续研究赋值、内联、栈布局的设计取舍时，可从[设计理念](../project_doc/DESIGN_PHILOSOPHY.md)进入。
