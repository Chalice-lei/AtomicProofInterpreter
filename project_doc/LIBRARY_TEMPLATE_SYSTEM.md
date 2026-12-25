# 模板库系统

`Library` 将可复用函数和结构体放在合约之外。导入者提供一个 `Contract`，在其中用函数名调用库函数，向它传递部署参数或运行时数据。

## 1. 从标准库导入函数

把下面的合约保存为 `p2pkh_demo.ct`。在仓库根目录使用 `./build/bin/utxo_Interpreter compile p2pkh_demo.ct` 编译，当前目录会生成 `p2pkh_demo.json`。

```ct
import std.p2pkh

Contract MyWallet:
    def main(signature: hex, pubKey: hex):
        ok = verifyP2PKH(signature, pubKey, self.pubKeyHash)
        return ok
```

[std.p2pkh](../stdlib/std/p2pkh.ct) 接收签名、公钥和预期公钥哈希三个参数。宿主合约将部署时绑定的 `self.pubKeyHash` 作为第三个实参，库函数只读取参数。这里使用小写 `return` 交回结果。改成大写 `Return` 会生成 `OP_RETURN`，此时前面的占位符需要有确定的字节长度，详见[语法规范](../doc/GRAMMAR_SPECIFICATION.md)。

## 2. 语法

### 2.1 Library 块定义

```bnf
library ::= "Library" library_name ":" NEWLINE INDENT [lib_member]+ DEDENT

library_name ::= IDENTIFIER ["." IDENTIFIER]*

lib_member ::= function | struct
```

- 关键字 `Library`（大写开头，与 `Contract`、`Struct` 风格一致）。
- 库名允许 dotted path（如 `std.p2pkh`），与 `import` 语法保持一致。
- 块内只允许 `def` 和 `Struct`，**禁止**：
  - 构造函数 `def __init__(...)`
  - 入口函数 `def main(...)`
- 不允许在库中定义 `global`。库函数可以读取宿主合约的全局常量。
- 需要宿主合约的部署参数时，推荐由调用方通过实参传入。例如 `std.p2pkh` 由调用方提供期望的公钥哈希。

### 2.2 顶层程序结构

```bnf
program ::= [library]* contract
```

一个翻译单元（经 import 展开后）由**零或多个 `Library` 块**加上**恰好一个 `Contract` 块**组成。`Library` 必须出现在 `Contract` 之前。

### 2.3 import 语法

```bnf
import_stmt ::= "import" dotted_path
             |  "import" QUOTED_PATH
```

`ImportResolver` 在词法分析之前逐行展开导入。将 `import` 单独写在一行，行尾不要追加注释。

- `import std.p2pkh` → 读取 `stdlib/std/p2pkh.ct` 并将其内容**就地替换** import 行。
- `import "./libs/my_lib"` 按包含这条语句的文件所在目录查找 `libs/my_lib.ct`。省略扩展名时自动补 `.ct`。
- 同一文件只展开一次，循环导入会报错。

展开后的源码中，库文件的 `Library std.p2pkh:` 块自然出现在用户 `Contract` 之前，由 parser 依次解析。

### 2.4 标准库实现

以下摘自 `stdlib/std/p2pkh.ct`。
```ct
Library std.p2pkh:

    def verifyP2PKH(signature: hex, pubKey: hex, pubKeyHash: hex):
        EqualVerify(Hash160(pubKey.Clone()), pubKeyHash)
        result = CheckSig(signature, pubKey)
        return result
```

## 3. 合并和调用

| 阶段 | 入口 | 行为 |
|---|---|---|
| 展开导入 | [ImportResolver](../src/lexer/import_resolver.cpp) | 递归展开导入，记录原始文件、源码和行号映射 |
| 语法分析 | [Parser](../src/parser/parser.cpp) | `parseContract()` 先调用 `parseLibrary()`，将库保存在 `ContractNode::libraries` |
| 库成员合并 | [LibraryMerger](../src/compiler/library_merger.cpp) | 将库成员移到用户成员前，更新父节点，标记函数的 `fromLibrary`，清空 `libraries` |
| 检查名称 | [CollectSymbolsVisitor](../src/compiler/collect_symbols_visitor.cpp) | 检查同名函数和同名结构体。调用时直接写函数名，不支持 `std.p2pkh.verifyP2PKH(...)` |
| 导出 ABI | [StaticInfoVisitor](../src/compiler/static_info_visitor.cpp) | 将库函数按私有函数处理，排除在公开 ABI 之外 |
| 生成字节码 | [ASTToBytecodeVisitor](../src/compiler/ast_to_bytecode_visitor.cpp) | 在 `m_privateFunctions` 中登记库函数，在调用点展开 |

`compile` 和 `run` 在 [ASTToBytecodePass](../src/ast_to_bytecode_pass.h) 中合并库，然后由 [ASTToBytecodeConverter](../src/compiler/ast_to_bytecode_converter.h) 解析全局常量并进入静态分析。
`ast` 的[前端](../src/compiler/frontend_pipeline.cpp)也会合并库并解析全局常量，之后直接解释 AST。

## 4. 定位标准库

本仓库随程序提供两个模块。

| 模块 | 调用方式 |
|---|---|
| [std.p2pkh](../stdlib/std/p2pkh.ct) | `verifyP2PKH(signature, pubKey, pubKeyHash)` |
| [std.schnorr](../stdlib/std/schnorr.ct) | `schnorrVerify(msg, R, s, pubKey, generator, modulus)`，使用范围见[示例说明](SCHNORR_VERIFICATION.md) |

### 4.1 stdlib 根目录查找顺序

由 `ImportResolver::findStdlibRoot()`（`src/lexer/import_resolver.cpp`）按以下优先级选择根路径。

1. 环境变量 `APC_STDLIB_PATH`
2. `user_preferences.json` 中的 `paths.stdlib` 配置项
3. 以可执行文件所在目录为基准，依次查找 `../share/apc/stdlib`、`stdlib`、`../stdlib` 和 `../../stdlib`
4. 若编译时定义了 `APC_DEFAULT_STDLIB_PATH`，检查该路径
5. 当前工作目录下的 `stdlib/`

解析器选定第一个存在的根路径。若该路径中缺少所需模块，会直接报错。

### 4.2 用户配置

可参考[示例配置](../user_preferences.example.json)在工作目录创建 `user_preferences.json`。已有配置时合并所需字段即可。`paths.stdlib` 指向包含 `std/` 的目录，相对路径从进程工作目录解析。`output.bytecode_format` 选择 CLI 编译产物格式，默认是 `legacy_v1`。

```json
{
  "paths": {
    "stdlib": "./stdlib"
  },
  "output": {
    "bytecode_format": "legacy_v1"
  }
}
```

如果只想为一次运行选择标准库，可在仓库根目录执行以下命令。

```bash
APC_STDLIB_PATH="$PWD/stdlib" ./build/bin/utxo_Interpreter compile p2pkh_demo.ct
```

## 5. 编写自定义 Library

### 5.1 文件模板

先在项目下创建 `libs/` 目录。

```ct
# libs/my_lib.ct
Library my.lib:

    Struct MyData:
        field1: hex
        field2: int

    def myHelper(data: MyData):
        EqualVerify(Size(data.field1), data.field2)
        Delete(data.field1)
```

把上面的库保存为 `libs/my_lib.ct`，再将以下合约保存为 `my_contract.ct`。

```ct
import "./libs/my_lib"

Contract Example:
    def main(data: MyData):
        myHelper(data)
        Return 1
```

### 5.2 约束

| 规则 | 原因 |
|---|---|
| 不可定义 `def main(...)` | main 是合约入口，库不是合约 |
| 不可定义 `def __init__(...)` | 构造函数属于合约生命周期 |
| 函数名不可与用户合约函数重名 | 合并到同一命名空间后由 `CollectSymbolsVisitor` 检查 |
| 结构体名必须唯一 | 库和合约共享相同的结构体命名空间 |
| 不可声明 `global` | 只在宿主合约头部声明，库函数可以引用它们 |

### 5.3 编译并检查

在 `my_contract.ct` 所在的仓库根目录执行以下命令。相对导入直接在包含 `import` 的文件旁查找 `libs/my_lib.ct`。

```bash
./build/bin/utxo_Interpreter compile my_contract.ct
./build/bin/utxo_Interpreter ast my_contract.ct main --param data.field1=0x01 --param data.field2=1
```

第一条命令生成 `my_contract.json`。第二条命令传入长度为 1 的字节串和预期长度 1，返回整数 `1`。将 `data.field2` 改为 `2` 会触发 `EqualVerify` 失败。

[库读取宿主全局常量](../test/global_constants/library_helpers.ct)的[调用示例](../test/global_constants/library_usage.ct)也能编译。该例中 `return TapeFlag` 在常量替换后变成返回字面量，超出 AST 对小写 `return` 的支持范围。可用 `./build/bin/utxo_Interpreter run test/global_constants/library_usage.ct main` 核对栈顶的 `0x544243323054415045`。

## 6. 核对导出结果

第 1 节的 `p2pkh_demo.ct` 在默认格式下导出以下信息。

| 字段 | 预期内容 |
|---|---|
| `abi` | 只有公开函数 `main` 及其 `signature`、`pubKey` 参数 |
| `functions` | `verifyP2PKH` 标为 `private`，`main` 标为 `public` |
| `unlock.main` | `<signature><pubKey>` |
| `lock.asm` | 包含 `OP_DUP OP_HASH160 <self.pubKeyHash> OP_EQUALVERIFY OP_CHECKSIG` |

当前示例在该指令序列前还有两个 `OP_SWAP`。栈布局和优化会影响完整指令序列，检查时请核对实际产物。含占位符的 `lock.hex` 是模板，执行前仍需绑定参数。关于本地签名模拟的限制，参见[内置函数](../doc/BUILTIN_FUNCTION_DOC.md)。
