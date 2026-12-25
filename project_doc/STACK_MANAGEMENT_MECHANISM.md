# 编译器栈管理机制

主栈保存运行时操作数和结果，副栈临时保存转移过去的值。编译时，[Scope](../src/bytecode/scope.h) 与
[SymbolTable](../src/bytecode/symtab.h) 还跟踪固定值、标识符和表达式的临时描述。
符号栈的一次 `push` 或 `pop` 可能只在编译器内部发生。核对实际栈变化时，应同时查看生成的指令。

## 位置与接口

| 接口 | 含义 |
|---|---|
| `push(name, type, data)` | 记录元素名称、类型和数据 |
| `pop()` | 弹出栈顶，返回可选的元素 |
| `getPos(name)` | 查询主栈位置，0 表示栈顶，向栈底递增 |
| `getPos(name, true)` | 查询副栈位置，计数方向相同 |
| `roll(position)` | 将指定位置的元素移到栈顶 |
| `getFixed(name)` | 查询固定区中的值 |

`getPos` 返回可选位置。查询结果为空时，需要检查该名称的绑定以及它实际所在的存储区域。
[SymbolTable::stackStatus](../src/bytecode/symtab.cpp) 分别输出三个区域。下例省略了实际地址。

```text
stack:<地址> | 0: "b"-"hex" | 1: "a"-"hex" |
altStack:<地址> | 0: "saved"-"hex" |
fixedStack:<地址> |
```

上述日志按栈顶到栈底排列，`utxo_Interpreter run` 的最终栈输出按栈底到栈顶排列。

## 从 AST 到栈操作

下列访问器均位于 [ast_to_bytecode_visitor.cpp](../src/compiler/ast_to_bytecode_visitor.cpp)。

### 赋值

`visit(AssignNode&)` 先求右值，再处理赋值目标。已有主栈标量首次绑定到新名称时，可以直接改名。
若源和目标各有一个可用的主栈槽，则复制源值到目标位置。若右值为新的运行时结果，则绑定结果槽并按需清理目标旧值。
固定值可先登记在固定区。各类赋值的可用性规则见[预分析指南](PRE_ANALYSIS_VISITOR_GUIDE.md)。

```ct
Contract PushValue:
    def main():
        x = Push(42)
        Return(x)
```

`Push(42)` 将数值压入主栈，绑定为 `x` 无需再次推送。默认编译时 `lock.hex` 以 `012a6a` 开头，
其中 `01 2a` 推入数值 42，`6a` 来自 `Return`。后面的[对齐填充](../src/bytecode_finalize_pass.h)不参与计算。

### 字面量与标识符

`visitLiteral` 将字面量的类型和编码暂存于符号栈，使用位置决定何时发出推送指令。
常用的[编码函数](../src/bytecode/bytecode_helper_fun.h) 会产生下列推送序列。

| 字面量 | 指令字节（十六进制） |
|---|---|
| `0` | `00`（`OP_0`） |
| `42` | `01 2a` |
| `"hello"` | `05 68 65 6c 6c 6f` |
| `0x1234` | `02 12 34` |

`visitIdentifier` 先处理 `self` 和绑定到成员占位符的形参。对于普通变量，先通过 `getPos` 查询主栈，
再通过 `getFixed` 查询固定区。读取主栈上的名称本身不会复制运行时数据。

### 调用与结果占位符

`processGenericFunctionCall` 按调用类型处理实参、准备栈位置、记录结果。
[CompilerPlaceholder](../src/util/compiler_placeholder.h) 生成形如 `/CompilerPlaceholder_<id>/` 的唯一标记，
用于在符号栈中代表已经生成的运行时结果。再次推送占位符对应的数据会破坏栈深。

例如执行 `length = Size(data)` 时，`OP_SIZE` 将长度压到栈顶，原字节串仍在下方。
随后执行 `NumEqualVerify(length, 32)`，比较消耗长度和常量 32，保留 `data`。

## 消费、借用与转移

- `Delete(x)` 先解析目标。固定值直接从固定区移除，主栈变量需要对应的移除指令。重复或重叠的删除目标会被拒绝。
- `x.Clone()` 复制仍可用的值。`Keep(x)` 标记离开作用域时应保留的栈值。两者都保留原值。
- `Move(x)` 转移所有权。最终的移栈开销取决于实参所在位置和后续运算。
- `SetAlt(x)` 将指定变量移到副栈。若 `x` 是可推送的固定值，编译器会先为其生成真实主栈槽。
- `SetMain(x)` 将指定变量移回主栈顶，保持其余副栈元素的相对顺序。目标在副栈深处时可能需要多条指令。

### 子作用域的副栈检查

[PreAnalysisVisitor::checkAltstackOperationAllowed](../src/compiler/pre_analysis_visitor.cpp) 默认禁止在
`if`、`else` 块和私有函数内调用 `SetAlt`、`SetMain`。该检查将以下划线开头的函数名识别为私有函数。
公开函数顶层的往返操作无需额外选项。

全局选项 `--asa`（`--allow-subscope-altstack`）放宽这项检查。后端仍需找到对应的槽位并检查分支的栈布局。
使用该选项时，应分别验证每条可达路径的主栈、副栈、恢复顺序和后续读取。
[分支移栈回归用例](../test/compiler_regression/branch_alt_location_merge.ct) 覆盖了只有一个分支改变变量存储位置的情况。

## 移栈与删除指令

`emitRoll` 及 [rollToTopHex 和 rollDropHex](../src/bytecode/bytecode_helper_fun.h) 根据位置选择指令。
下表给出单个槽位的基本操作。多槽位操作还可能经过[栈排列规划](../src/bytecode/stack_permutation_planner.cpp)
和[字节码局部优化](../src/bytecode_peephole_pass.h)。

| 距栈顶的位置 | 移至栈顶 | 直接移除 |
|---|---|---|
| 0 | 无指令 | `OP_DROP` |
| 1 | `OP_SWAP` | `OP_NIP` |
| 2 | `OP_ROT` | `OP_ROT OP_DROP` |
| 3 及以上 | 推入位置，执行 `OP_ROLL` | 推入位置，执行 `OP_ROLL OP_DROP` |

以左侧为栈顶，`[A, B, C, D]` 执行 `OP_ROT` 后变为 `[C, A, B, D]`。
该指令的编码为 `7b`。局部优化还可将 `OP_2 OP_ROLL` 缩短为 `OP_ROT`。

```ct
Contract Rotate:
    def main(a: hex, b: hex, c: hex):
        EqualVerify(a, 0x01)
        Return(Cat(b, c))
```

默认编译的可执行部分为 `7b0101887e6a`。第一条指令 `OP_ROT` 把位置 2 的 `a` 移到栈顶。
比较消耗 `a` 和 `0x01` 后，`OP_CAT` 拼接剩余的 `b`、`c`。

将示例保存为 `Rotate.ct`，启用 `BUILD_DEBUGGER` 构建后，可在仓库根目录导出实际执行轨迹。

```bash
./build/bin/utxo_Interpreter run Rotate.ct main 0x01 0x02 0x03 --stack-trace-output stack_trace.json
```

执行结束后，主栈应只剩 `0x0203`，副栈为空。将第一个实参改为 `0x00` 后，执行会在
`OP_EQUALVERIFY`（PC 2）处失败，模拟器报告 `OP_VERIFY failed: value is false or zero`。

## 条件分支的状态合并

运行时条件的各条路径可能给同一个外层变量绑定不同的值。需要在分支内生成相应指令，才能让合流后的读取取到正确值。

1. `visit(IfNode&)` 求值并消费条件后，保存入口符号表、主栈和副栈状态。两条分支从相同状态开始。
2. `collectIfMergeSymbols` 收集入口已可见且在分支中被赋值或移动的槽位，包含字段和数组元素。
3. 对带 `else` 的分支，`materializeBranchSymbols` 在可继续执行的路径末尾将固定值推入运行时栈，并按合流目标调整槽位与顺序。两条路径都将变量留在副栈时，它可继续留在副栈。
4. `validateBranchMerge` 检查主栈和副栈布局，`buildMergedBranchState` 重建父作用域的符号与固定区。大写 `Return` 终止脚本的路径不参与后续合并。私有函数的小写 `return` 还需为调用方保留返回槽。
5. 没有 `else` 时，条件为假相当于空分支。若真分支可继续执行，编译器会通过 `Scope::compareControlFlowStates` 检查出口与入口是否兼容。

```ct
Contract BranchValue:
    def main(flag: bool):
        x: int = 0
        if flag:
            x = 1
        else:
            x = 2
        Return(x)
```

本例的可执行部分为 `OP_IF OP_1 OP_ELSE OP_2 OP_ENDIF OP_RETURN`。
两个常量分别在分支内推入主栈，合流后直接使用对应的栈槽。传入 `1` 时得到 `1`，传入 `0` 时得到 `2`。
当前编译器会对两次字面量赋值给出警告，仍可生成上述脚本。

## 回归验证

以 `-DBUILD_TESTING=ON` 配置并构建后，从仓库根目录运行以下测试，覆盖栈排列、删除、符号表、条件语句和局部优化。

```bash
ctest --test-dir build -R '^(stack-permutation-planner|delete-builtin-function|symbol-table-state|if-lowering-state|bytecode-peephole-pass)$' --output-on-failure
```
