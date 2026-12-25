# 所有权预分析指南

[PreAnalysisVisitor](../src/compiler/pre_analysis_visitor.cpp) 在生成字节码前检查变量的声明、使用、借用和转移。
[ASTToBytecodeConverter::convert](../src/compiler/ast_to_bytecode_converter.h) 在解析全局常量、检查符号和收集静态信息后调用它。
通过预分析后，编译器才继续折叠常量、规划生命周期、生成字节码。

## 如何判断变量能否再次使用

[VariableInfo](../src/compiler/pre_analysis_visitor.h) 分别记录来源、使用状态和存储位置。
`hasOwnership()` 只对 `STACK_DATA` 返回真。确定某个操作是否会消费值时，还要考虑当前栈槽、操作类型以及是否已经删除绑定。

| 来源 `DataSource` | 示例 | 读取规则 |
|---|---|---|
| `CONTRACT_MEMBER` | `self.pubKey` 等成员占位符 | 每次引用可以分别生成脚本数据 |
| `CONSTANT_VALUE` | 字面量、可静态求值的整数表达式 | 可重复引用，删除后须重新绑定 |
| `BUILTIN_OBJECT` | `BVM`、`self` 等内置对象 | 可反复访问对象，取值后生成的运行时栈值仍受所有权规则约束 |
| `STACK_DATA` | 公开函数的参数、`Hash160(data)` 的结果 | 普通按值读取受单次使用规则约束 |

`StorageResidency` 区分未绑定（`UNBOUND`）、固定值（`FIXED_VALUE`）、主栈（`MAIN_STACK`）和副栈（`ALT_STACK`）。
对于普通栈标量，`VariableState` 按下列规则变化。

- 新声明或重新绑定到新值后处于 `DECLARED` 状态。
- `useVariable` 按值读取使状态变为 `USED`。此时再次按值读取会触发 `is consumed more than once`。
- `borrowVariable` 检查值是否可用，记录借用并保留原状态。
- `consumeVariable` 将状态设为 `CONSUMED`，清除存储位置。此时再读取会触发 `has been consumed and cannot be used again`。

## 赋值与调用

`visit(AssignNode&)` 先判断目标和源是否已有主栈槽，再分析右值。`bindAssignmentTarget` 处理首次绑定、重新赋值以及整数组转移。
下表中的标量示例以尚可使用的运行时变量为前提。

| 用法 | 对绑定的影响 |
|---|---|
| `newName = value` | 首次绑定到已有主栈标量时，原槽位改名，原名失效 |
| `target = value` | 两端各有一个可用的主栈标量槽时，将值复制到目标，保留来源 |
| `value.Clone()` | 借用原值并创建副本 |
| `Size(value)` | 借用字节串，原值仍可用，返回长度 |
| `Keep(value)` | 标记离开作用域时要保留的栈值，不生成复制指令 |
| `Delete(value)` | 移除绑定，包括固定值的绑定 |
| `Move(values[i])` | 消费指定元素，其他元素保持原状态 |
| `SetAlt(value)`、`SetMain(value)` | 在主栈和副栈间转移，恢复到主栈后可使用该值 |

构造函数把 `Hash160`、`CheckSig`、`Sha256`、`Ripemd160`、`Verify` 加入 `m_consumingOperations`。
`visit(CallNode&)` 分析这些调用的实参后，对相应的变量或字段显式标记消费。
其他调用也可能通过按值读取使栈变量失效，因此不能仅靠这份集合判断值是否可复用。

### 数组、结构体和内联

- `elementOwnership` 按下标记录固定数组的元素可用性，`fieldOwnership` 按路径记录结构体字段的使用状态。两者分别配有 `elementStorage` 和 `fieldStorage`。
- 读取数组元素还要检查数组整体是否已消费。将整个固定数组传给接收该类型的内联函数时，调用方转移整个数组的使用权。
- 分析私有函数和库函数时保存外层变量表，结束后恢复。形参可能在调用处绑定到成员占位符或实际栈值，部分检查推迟到字节码生成阶段。
- 进入下一个公开函数时保留副栈变量，由后端验证槽位和顺序。`SetAlt`、`SetMain` 的子作用域限制及分支合流方式见[栈管理机制](STACK_MANAGEMENT_MECHANISM.md)。

### 条件与路径合并

`if flag:` 直接消费条件栈值。`if Equal(Hash160(data), expected):` 在判断结果前已执行 `Hash160`，因此也会消费 `data`。

对于可静态求值的整数条件，预分析只进入选中的分支，更新入口处已可见的绑定。
对于运行时条件，从相同的入口状态分别分析真、假两条路径。没有 `else` 时，条件为假的路径保持入口状态。

仅能到达后续语句的路径参与所有权合并。两条路径都继续执行时，`mergeBranchStates` 对普通栈值和字段优先保留已消费状态，
对数组元素取两条路径可用性的交集。两边相同的静态整数值可以继续用于常量求值。生成字节码时还须检查具体的主栈和副栈布局。

## 独立编译示例

将任一代码块单独保存为 `example.ct`，在仓库根目录运行 `./build/bin/utxo_Interpreter compile example.ct`。
示例仅用于验证编译行为。最后一个示例应当编译失败。

### 在首次消费前复制公钥

```ct
Contract VerifyContract:
    def __init__(pubKeyHash: hex20):
        self.pubKeyHash = pubKeyHash

    def main(signature: hex, pubKey: hex):
        EqualVerify(Hash160(pubKey.Clone()), self.pubKeyHash)
        Return(CheckSig(signature, pubKey))
```

`Hash160` 消费副本，`CheckSig` 使用原始公钥。构造函数中声明的 `hex20` 确定了 `OP_RETURN` 前成员占位符的字节长度。

### 用 Size 借用数据

```ct
Contract SizeCheck:
    def main(data: hex):
        length = Size(data)
        NumEqualVerify(length, 32)
        Return(Sha256(data))
```

`OP_SIZE` 保留原数据并在栈顶压入长度。检查长度后仍可消费 `data`。
如果先创建 `copy = data.Clone()` 再读取 `Size(copy)`，还需使用或清理 `copy`。

### 主副栈往返

```ct
Contract StackContract:
    def main(data: hex):
        SetAlt(data)
        SetMain(data)
        Return(Sha256(data))
```

`SetMain` 恢复传给 `SetAlt` 的同一变量。示例位于公开函数顶层，使用默认选项即可编译。

### 分别消费结构体字段

```ct
Contract PairDigest:
    Struct Pair:
        left: hex
        right: hex

    def main(pair: Pair):
        a = Sha256(pair.left)
        b = Sha256(pair.right)
        Return(Cat(a, b))
```

消费左字段后仍可读取右字段。当前版本会对整体参数 `pair` 给出未使用警告，生成的 `lock.asm` 中可以看到两次 `OP_SHA256`。

### 在两个分支分别消费同一个值

```ct
Contract FlagContract:
    def __init__(expected256: hex32, expected160: hex20):
        self.expected256 = expected256
        self.expected160 = expected160

    def main(data: hex, flag: bool):
        if flag:
            EqualVerify(Sha256(data), self.expected256)
        else:
            EqualVerify(Hash160(data), self.expected160)
        Return 1
```

每条路径只使用一次 `data`。两条路径都已消费 `data`，分支后不能再次读取它。

### 在分支内借用，合流后消费

```ct
Contract Branch:
    def main(data: hex, flag: bool):
        if flag:
            EqualVerify(Size(data), 20)
        Return(Sha256(data))
```

真分支读取长度，假分支保留入口状态。合流时两条路径上的 `data` 均可使用。

### 重复消费的失败用例

```ct
Contract DoubleUse:
    def main(data: hex):
        a = Sha256(data)
        Return(Cat(a, Hash160(data)))
```

第二个哈希调用会报 `Variable 'data' has been consumed and cannot be used again`。
如果需要两个结果，可将第一次调用改为 `a = Sha256(data.Clone())`。

`ast` 子命令使用 [ASTInterpreter](../src/interpreter/ast_interpreter.cpp) 直接求值，跳过上述预分析。
本例在 `ast example.ct main 0x01` 下可以返回结果，即使同一源码无法编译。验证所有权规则应以 `compile` 的诊断为准。

## 扩展与回归

新增操作时，先确定实参是否借用、是否需要主栈槽位和返回值数量，再核对
[调用分析](../src/compiler/pre_analysis_visitor.cpp) 和[字节码生成](../src/compiler/ast_to_bytecode_visitor.cpp) 是否一致。
测试应覆盖下标、字段、私有函数实参和分支合流，并对照 AST 解释路径所支持的行为。

在仓库根目录可直接运行所有权回归。若已用 `-DBUILD_TESTING=ON -DBUILD_DEBUGGER=ON` 配置并构建项目，也可通过 CTest 同时检查作用域和栈安全。

```bash
bash test/compiler_regression/run_ownership_regression.sh
ctest --test-dir build -R '^(ownership-regression|for-scope-regression|range-noelse-regression|stack-safety-regression)$' --output-on-failure
```
