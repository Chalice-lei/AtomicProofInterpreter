# 字节码生成优化机会分析

以下沿用原清单中的 3.1 至 3.13 编号，按当前解释器的编译管线区分已实现规则和可继续测量的方向。

## 一、先确认比较的产物

[标准编译管线](../src/compiler/bytecode_pipeline.cpp) 在导出 JSON 时依次运行 `LexerPass`、`ParserPass`、`ASTToBytecodePass`、`BytecodePeepholePass`、`BytecodeFinalizePass` 和 `ExportResultsPass`。

- [AST 转换器](../src/compiler/ast_to_bytecode_converter.h) 先解析全局常量，再检查符号、收集静态信息、预分析、折叠常量、规划值的生命周期，最后生成候选指令。
- [BytecodeGenerator](../src/bytecode/bytecode_generator.h) 使用[带类型的指令](../src/bytecode/bytecode_ir.h)。`BytecodeArtifact` 同时描述锁定脚本、解锁模板、构造参数和布局要求。`instructions()` 为旧调用方提供兼容表示。
- [布局](../src/bytecode_finalize_pass.h)和[导出](../src/export_results_pass.h)会影响最终结果。默认的 `legacy_v1` 在可执行区以 `OP_RETURN` 结尾时，按 64 字节边界填充该区，保留不可变后缀。`canonical_v2` 会把具体布局留到[物化](../src/bytecode/bytecode_materializer.cpp)时确定。

比较时固定构建配置、编译参数、产物格式和构造参数。完整十六进制脚本的长度为字符数除以二。含占位符的 `legacy_v1` 脚本只能先统计已知字节，并另记占位符序列。`canonical_v2` 有未绑定参数时导出 `lock.template` 和 `lock.relocations`，需用同一组实参物化后再计总长。JSON 文件大小、ASM 项数和调试 PC 数量都不能代替脚本字节数。

## 二、已有的局部优化

| 范畴 | 当前行为 | 实现位置 |
|---|---|---|
| 常量传播 | 单次赋值的标量字面量和各项均为字面量的数组可参与传播。循环目标及重复赋值需保守处理 | [constant_folder.cpp](../src/compiler/constant_folder.cpp) |
| 小整数与压栈 | `0`、`-1`、`1..16` 使用对应短指令。编码器根据载荷及策略选择 Push 编码 | [bytecode_helper_fun.h](../src/bytecode/bytecode_helper_fun.h)、[script_codec.h](../src/bytecode/script_codec.h) |
| 浅栈操作 | `ROLL(0)` 无需发码，深度 1、2 可用 `OP_SWAP`、`OP_ROT`，移除次栈顶可用 `OP_NIP` | [栈操作](../src/compiler/ast_to_bytecode_visitor.cpp)、[辅助函数](../src/bytecode/bytecode_helper_fun.h) |
| 算术表达式 | 根据栈位置及可交换性减少搬运，在适用时把加减 1 转为 `OP_1ADD` 或 `OP_1SUB` | [表达式生成](../src/compiler/ast_to_bytecode_visitor.cpp) |
| 作用域和赋值 | 作用域退出时按位置清理栈槽，部分新绑定可直接重命名 | [控制流与赋值](../src/compiler/ast_to_bytecode_visitor.cpp) |

## 三、原有提案逐项复核

### 3.1 字节码窥孔优化（已实现）

[BytecodePeepholePass](../src/bytecode_peephole_pass.h) 已处理相邻两条和三条指令的重写。例如可以消去完整常量压栈后紧跟的 `OP_DROP`，或把连续两次 `OP_DROP` 合并为 `OP_2DROP`。

删除 `OP_DUP OP_DROP` 和 `OP_SWAP OP_SWAP` 分别需要证明至少有一个和两个输入。双重取反合并要求前序指令能证明输入是规范布尔值。新规则要保留栈下溢等失败行为，避免跨越控制流或不可变数据边界，并同步重映射调试 PC。结构化分支的公共尾部另见 [StructuredIfTailOptimizer](../src/bytecode/structured_if_tail_optimizer.cpp)。

### 3.2 死分支与空循环（已实现）

[ConstantFolder::foldStmt](../src/compiler/constant_folder.cpp) 对可确定的数字条件保留选中分支，并通过 [RangePlan](../src/compiler/range_plan.cpp) 判断静态循环是否为空。预分析先于折叠，不能依赖剪枝跳过源程序的合法性检查。验证类调用具有可观察的失败行为，不能套用普通死代码规则。

### 3.3 表达式语句的结果清理（已实现，按结果类型区分）

[visit(ExprStmtNode&)](../src/compiler/ast_to_bytecode_visitor.cpp) 对非调用表达式检查主栈增长量，只有实际发出了指令才插入 `OP_DROP`。只增加编译期占位符时清理符号即可。未使用的结构体调用结果会报错。其他调用可能把值移入副栈，仅凭编译期占位符数量无法判断应删除的真实栈项。

### 3.4 常量折叠的运算覆盖（可扩展）

[StaticIntegerEvaluator](../src/compiler/static_integer_evaluator.cpp) 支持一元负号、逻辑非、整数算术、比较和逻辑运算，并检查溢出和除数为零等情况。评估字节串拼接等额外规则时，先核实[语言语法](../doc/GRAMMAR_SPECIFICATION.md)、内置函数行为及长度约束，再验证折叠前后的载荷和错误行为。

### 3.5 逻辑运算的常量边界（已实现）

[ConstantFolder::foldExpr](../src/compiler/constant_folder.cpp) 先递归处理两侧表达式。左侧为数值常量时，`0 && x` 可折为 0，`非零 || x` 可折为 1。右侧为常量时不可据此跳过左侧求值。编译期折叠也不能保证右侧表达式免于静态诊断。

### 3.6 跨分支的副栈保存（原假设已失效）

[控制流生成](../src/compiler/ast_to_bytecode_visitor.cpp) 从同一入口状态编译两个分支。两臂都能到达汇合点时，按需要物化分支值并检查主栈、副栈布局是否兼容。后续应测量汇合时的物化和搬运成本。仅用写集合删掉搬运可能破坏副栈布局。

### 3.7 赋值时选择栈操作序列（已实现）

[emitCopyAssignment](../src/compiler/ast_to_bytecode_visitor.cpp) 用旧序列的字节数约束 [StackPermutationPlanner](../src/bytecode/stack_permutation_planner.h) 的搜索。复制规划的源和目标深度上限由 `MAX_COPY_DEPTH` 给出，无法取得候选时回退到原序列。扩展搜索窗口需同时统计编译时间与脚本长度。

### 3.8 活跃性分析与死变量消除（已实现，范围受限）

常量折叠器可删除仅一次赋值、从未读取、初始化为空或字面量的变量声明。普通表达式也可能消费输入，不能只检查返回值是否被读取。[AstLifetimePlanner](../src/compiler/ast_lifetime_planner.h) 在折叠后生成控制流图，[ValueLifetimeAnalyzer](../src/compiler/value_lifetime_analysis.h) 区分逻辑值和实际共享的存储，分析活跃性、别名、消费与逃逸。

### 3.9 最后一次使用后提前清理（已实现，要求严格收益）

[转换器](../src/compiler/ast_to_bytecode_converter.h) 在候选确实执行了提前清理时，额外生成未启用该方案的基线。只有解锁模板和符号序列相同、已知字节数可比较且候选严格更短时，才采用提前清理。这个比较发生在后续窥孔和布局处理之前，最终收益还需按第一节复测。

### 3.10 结构体字段访问复用（待评估）

在[复合类型生成](../src/compiler/ast_to_bytecode_visitor.cpp)中选取同一字段多次只读的样例，对比重复访问和保留临时副本的总成本。字段赋值、移动、变量别名及分支汇合会影响副本的有效性。额外栈槽也可能增加其他访问的深度。

### 3.11 类型信息与 PushData 编码（原建议需收窄）

[占位符的预期长度](../src/compiler/ast_to_bytecode_converter.h) 已能传给字节码产物。固定类型可用于检查载荷长度，实际编码仍取决于字节内容和产物格式。可优先比较载荷长度在 75/76、255/256 和 65535/65536 字节处的编码与物化结果，保留旧格式的兼容性。

### 3.12 小函数内联（已实现）

[私有函数及库函数](../src/compiler/ast_to_bytecode_visitor.cpp) 先登记，再在[调用点](../src/compiler/ast_to_bytecode_visitor.cpp)展开。后续可研究多次展开产生的重复指令，并验证参数绑定、多返回值、子作用域副栈限制与调试映射。

### 3.13 重复字节串的复用（局部已实现，更大范围待评估）

窥孔阶段已能用 `OP_DUP` 复用部分相邻的相同常量。对不相邻的长字节串，要把额外的保存、取用、清理和栈深变化一起计入成本。优先在单个基本块内测量，避免把临时值带过分支或改变显式副栈布局。

## 四、验证建议

在项目根目录使用已配置 `BUILD_TESTING=ON` 的构建目录。调试信息回归还需启用 `BUILD_DEBUGGER`。

```bash
cmake --build build
ctest --test-dir build --output-on-failure -R '^(static-integer-evaluator|range-plan|ast-lifetime-planner|value-lifetime-analysis|stack-permutation-planner|structured-if-tail-optimizer|bytecode-peephole-pass|bytecode-finalize-pass|bytecode-materializer|export-results-pass|if-lowering-state|compiler-regression|debugger-branch-provenance|debugger-regression)$'
```

[编译回归](../test/compiler_regression/run_compiler_regression.sh)和[分支合流测试](../test/compiler_regression/if_lowering_state_test.cpp)可用于检查深浅栈赋值、循环、私有调用、复合类型和分支合流。对比基线与候选时，检查正常输出、预期失败结果、ABI、解锁模板、最终栈、不可变后缀和调试映射。逐项报告脚本字节数与编译耗时。
