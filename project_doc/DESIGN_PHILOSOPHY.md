# AtomicProof Interpreter 设计原则

同一份 `.ct` 源码可以走两条执行路径。排查问题时，先确定需要观察的是源码求值、编译诊断还是最终脚本。

| 入口 | 处理方式 | 主要观察对象 |
|---|---|---|
| `compile` | [ASTToBytecodeConverter](../src/compiler/ast_to_bytecode_converter.h) 收集静态信息、预分析、折叠常量、规划生命周期并生成字节码 | 编译诊断、导出的 `lock.asm` 和 `lock.hex` |
| `run` | [BytecodeRunner](../src/interpreter/bytecode_runner.cpp) 编译后由 [BVM 模拟器](../src/debugger/vm/bvm_simulator.cpp) 执行 | 实际指令、主栈和副栈 |
| `ast` | [前端](../src/compiler/frontend_pipeline.cpp) 生成 AST，[ASTInterpreter](../src/interpreter/ast_interpreter.cpp) 直接解释支持的语法子集 | 运行时变量和返回值 |

`ast` 跳过字节码生成所用的所有权预分析。要判断合约能否编译，请用 `compile`。要核对移栈指令和运行结果，请用启用调试器构建的 `run`。

## 复用已有栈槽

变量名称可以是已有栈槽的标签。若已有位置满足要求，[赋值访问器](../src/compiler/ast_to_bytecode_visitor.cpp) 就能复用该位置，省去额外的运行时指令。

| 标量赋值场景 | 编译器处理 |
|---|---|
| 新变量绑定到主栈中已有的标量 | `Scope::renameAtPosition` 原地改名，原名失效 |
| 源和目标各有一个可用的主栈槽 | `emitCopyAssignment` 复制到目标位置，保留来源 |
| 右值是运行时计算结果 | 将目标绑定到结果槽，必要时清理旧值 |
| 右值是编译期常量 | 可以存入固定区，使用时再发出指令 |

### 数组元素的标签

对于按栈槽展开的固定数组，编译器可以用编译期下标定位标量元素。后续运算可能仍需调整操作数顺序。

```ct
Contract ArraySum:
    def main(numbers: int[3]):
        first = numbers[0]
        second = numbers[1]
        Return(first + second + numbers[2])
```

将函数体替换为 `Return(numbers[0] + numbers[1] + numbers[2])`，两版在本仓库默认编译选项下的可执行部分均为
`7b7b937c936a`，即 `OP_ROT OP_ROT OP_ADD OP_SWAP OP_ADD OP_RETURN`。两次局部绑定没有增加指令。
`OP_ROT` 和 `OP_SWAP` 负责排列加法的操作数。[最终处理阶段](../src/bytecode_finalize_pass.h) 还会在
`OP_RETURN` 后按需添加填充，使可执行部分连同填充按 64 字节对齐。查看完整的 `lock.hex` 时要计入这部分。

## 按元素和字段跟踪所有权

[VariableInfo](../src/compiler/pre_analysis_visitor.h) 记录值是否可用及其存储位置。
固定数组通过 `elementOwnership` 和 `elementStorage` 逐项跟踪，结构体用
`fieldOwnership` 和 `fieldStorage` 逐字段跟踪。消费 `pair.left` 后仍可使用 `pair.right`。

整体转移数组，或将整个数组传给接收固定数组的内联函数时，调用方失去整个数组的使用权。
需要重用一个栈值时，可以在首次消费前用 `.Clone()` 获取副本。详见[预分析指南](PRE_ANALYSIS_VISITOR_GUIDE.md)。

### 展开后的栈槽数

[calculateElementStackSize](../src/compiler/pre_analysis_visitor.cpp) 递归累加结构体字段的栈槽数。
生成字节码时，[getStructFieldsExpanded](../src/compiler/ast_to_bytecode_visitor.cpp) 展开字段路径。
下表按独立字段计算，打包为一个字节串的值需按实际布局判断。

| 元素类型 | 单个元素的栈槽数 | 固定数组示例 |
|---|---|---|
| `int`、`string`、`hex`、`bool` | 1 | `int[5]` 占 5 个槽 |
| 含两个 `int` 字段的 `Point` | 2 | `Point[3]` 占 6 个槽 |
| 含一个 `Point` 和一个 `int` 的 `Complex` | 3 | `Complex[2]` 占 6 个槽 |

### 显式转移

```ct
Contract ExplicitMove:
    def main(values: hex[2]):
        first = Move(values[0])
        Return(Cat(first, values[1]))
```

`Move` 消费元素 0，元素 1 仍然可用。将最后一行改成 `Return(Cat(first, values[0]))` 会报
`Array element 'values[0]' has been consumed`。
[内建函数](../src/bytecode/bytecode_builtin_function.h) 中的 `Move` 自身不发出操作码，
但实参准备和后续计算会受到栈布局的影响。本例的可执行部分是 `OP_SWAP OP_CAT OP_RETURN`。

## AST 节点与负数

[语法分析器](../src/parser/parser.cpp) 用 `LiteralNode` 表示 `42`、`"hello"`、`0x1234` 等字面量，
用 `OpNode` 表示 `a + b`、`a != b` 等运算。`parseUnaryExpression` 递归处理一元减号。
解析 `-1` 时，`OpNode` 的左操作数为空，右操作数为数值 `1` 的字面量节点。`-x` 也走这条解析路径。

[静态整数求值器](../src/compiler/static_integer_evaluator.cpp) 和[常量折叠器](../src/compiler/constant_folder.cpp)
处理编译时可求值的表达式。单独返回 `-1` 时可生成 `OP_1NEGATE`。对于整数参数 `x`，
[字节码局部优化](../src/bytecode_peephole_pass.h) 可以将 `x + (-1)` 缩短为 `OP_1SUB`。

## 编译期符号与运行时数据

[Scope](../src/bytecode/scope.h) 和 [SymbolTable](../src/bytecode/symtab.h) 跟踪主栈、副栈和固定区。
主栈存放运行时操作数和结果，副栈暂存转移过去的值。固定区保存编译时已知数据。
在固定区登记常量不占运行时栈槽，使用该值时仍可能需要推送指令。
成员占位符（如 `self.x`）和[内置对象](../src/bytecode/bytecode_builtin_struct.h)的取值指令（如 `BVM.unlockingInput`）也可以先用符号描述。

[StackElement](../src/util/op_stack.h) 用三个字节序列保存名称、类型、数据，
分别由 `getName()`、`getType()`、`getData()` 读取。`Scope::push` 接受完整对象、字节数据或字符串参数。
字符串重载的第三个参数默认为空。名称引用和已编码字面量都可以暂存于符号栈。

```cpp
m_scopePtr->push(node.name, "", node.name);
m_scopePtr->push(numberHex, "num", numberHex);
```

具体栈效果见[栈管理机制](STACK_MANAGEMENT_MECHANISM.md)。
AST 解释路径则由 [Environment](../src/interpreter/environment.cpp) 管理 [RuntimeSlot](../src/interpreter/runtime_slot.h)，
其中分别记录 `RuntimeValue`、声明类型、可用状态、存储类别及离开作用域时是否保留。

## Script 数值编码

[numberToScriptHex 和 scriptHexToNumber](../src/bytecode/bytecode_helper_fun.h) 负责数值推送的编码和解码。
`0`、`-1` 和 `1` 到 `16` 有专用操作码，例如 `OP_1NEGATE` 的编码为 `4f`。
普通数据推送需先取出完整数据段。数值按小端字节序排列，只有最后一个字节的最高位表示符号。
例如 `128` 的数据字节为 `80 00`，`-128` 为 `80 80`。

[processSliceBuiltin](../src/compiler/ast_to_bytecode_visitor.cpp) 处理 `value.Slice(start, length)` 的立即数时，
先通过 `isStrictScriptNumberHex` 检查编码，再解码边界。起点为 `0` 或 `-1` 表示从头开始，长度为 `-1` 表示取到末尾。
同时使用两个边界标记会被拒绝。
