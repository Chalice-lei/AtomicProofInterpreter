# 类Python脚本语言语法规范

本文描述 AtomicProof Interpreter 的 `.ct` 前端及字节码编译规则。`ast` 命令执行其中的一个子集，尤其要注意小写 `return` 的限制。完整合约和命令见[语法示例](GRAMMAR_EXAMPLES.md)。

## 核心语法（扩展 BNF）

下列规则描述 `import` 展开后的普通合约文件。`[...]` 表示可选，`[...]*` 和 `[...]+` 表示重复零次及以上、一次及以上。类型、数组大小和控制流还有下文说明的静态约束。

```bnf
// 程序结构
program ::= [library]* contract

// 库定义 (可被合约 import 复用的函数 / 结构体集合)
library ::= "Library" library_name ":" NEWLINE INDENT [lib_member]+ DEDENT
library_name ::= IDENTIFIER ["." IDENTIFIER]*
lib_member ::= function | struct    // 禁止 constructor 和 def main

// 合约定义
contract ::= "Contract" IDENTIFIER ":" NEWLINE INDENT [global_decl]* [member]* DEDENT

// 合约级只读编译期常量（必须位于所有 Struct / def 之前）
global_decl ::= "global" IDENTIFIER "=" scalar_literal NEWLINE
scalar_literal ::= NUMBER | HEX | STRING | ADDRESS

member ::= function | struct | constructor

// 函数定义
function ::= "def" IDENTIFIER "(" [parameter_list] ")" ["->" return_type] ":" block

constructor ::= "def" "__init__" "(" [parameter_list] ")" ":" block

parameter_list ::= parameter ["," parameter]*
parameter ::= IDENTIFIER ":" TYPE
return_type ::= TYPE | "{" TYPE ["," TYPE]* "}"

// 结构体定义
struct ::= "Struct" IDENTIFIER ":" NEWLINE INDENT [field]+ DEDENT
field ::= IDENTIFIER ":" (field_type | compound_type) NEWLINE
field_type ::= IDENTIFIER ["[" NUMBER "]"]
compound_type ::= "{" compound_field ["," compound_field]* "}"
compound_field ::= IDENTIFIER ":" (FIXED_HEX | "uint64" "[" NUMBER "]")

// 语句
statement ::= if_statement
           | for_statement
           | return_statement
           | assignment_statement
           | destructure_assignment
           | variable_declaration
           | expression_statement

block ::= NEWLINE INDENT [statement]* DEDENT

if_statement ::= "if" expression ":" block ["else" ":" block]
for_statement ::= "for" IDENTIFIER "in" "Range" "(" range_args ")" ":" block
range_args ::= expression ["," expression ["," expression]]

return_statement ::= "Return" expression NEWLINE
                   | "return" expression NEWLINE

assignment_statement ::= (IDENTIFIER | field_access | index_access) "=" expression NEWLINE

destructure_assignment ::= "{" identifier_list "}" "=" expression NEWLINE

identifier_list ::= IDENTIFIER ["," IDENTIFIER]*

variable_declaration ::= IDENTIFIER ":" (IDENTIFIER | compound_type | fixed_uint64) ["=" expression] NEWLINE
                       | IDENTIFIER ":" IDENTIFIER "[" [expression] "]" ["=" array_literal] NEWLINE
fixed_uint64 ::= "uint64" "[" NUMBER "]"

expression_statement ::= expression NEWLINE

// 表达式
expression ::= binary_expression
            | unary_expression
            | primary_expression

binary_expression ::= expression binary_operator expression

unary_expression ::= unary_operator expression

primary_expression ::= IDENTIFIER
                    | literal
                    | function_call
                    | method_call
                    | field_access
                    | index_access
                    | array_literal
                    | brace_expression
                    | "(" expression ")"

index_access ::= expression "[" expression "]"
array_literal ::= "[" [expression_list] "]"
brace_expression ::= "{" [expression_list] "}"

expression_list ::= expression ["," expression]*

function_call ::= IDENTIFIER "(" [argument_list] ")"

method_call ::= expression "." IDENTIFIER "(" [argument_list] ")"

field_access ::= expression "." IDENTIFIER

argument_list ::= expression ["," expression]*

// 字面量
literal ::= NUMBER | HEX | STRING | ADDRESS

// 操作符
binary_operator ::= "+" | "-" | "*" | "/"
                 | "==" | "!=" | "<" | ">" | "<=" | ">="

unary_operator ::= "-"

// 词法元素
IDENTIFIER ::= [a-zA-Z_][a-zA-Z0-9_]*
NUMBER ::= [0-9]+
HEX ::= ("0x" | "0X") [0-9a-fA-F]+
STRING ::= '"' [^"]* '"'
ADDRESS ::= '"1' [1-9A-HJ-NP-Za-km-z]{33} '"'
FIXED_HEX ::= "hex" [0-9]+
TYPE ::= IDENTIFIER ["[" [NUMBER] "]"]
NEWLINE ::= '\n'
INDENT ::= 增加缩进级别
DEDENT ::= 减少缩进级别
```

## 1. 程序结构

### 1.1 程序定义
```
program ::= [library]* contract
```

一个程序由**零或多个库 (Library) 块**加上**恰好一个合约 (Contract) 块**组成。库块必须出现在合约之前（通常来自 `import` 展开）。

### 1.2 合约定义
```
contract ::= "Contract" IDENTIFIER ":" NEWLINE INDENT [global_decl]* [member]* DEDENT

member ::= function | struct | constructor
```

合约以关键字 `Contract` 开始，后跟合约名称，使用 Python 风格的缩进结构。

### 1.3 合约级全局常量

```bnf
global_decl ::= "global" IDENTIFIER "=" scalar_literal NEWLINE
scalar_literal ::= NUMBER | HEX | STRING | ADDRESS
```

`global` 声明是合约级、只读、编译期的标量常量。它们必须紧跟在
`Contract` 头部之后，并位于所有 `Struct` 和 `def` 之前。类型由字面量
自动推断。初始值不支持函数调用、数组、结构体或一般表达式。

```python
Contract TBC20Contract:
    global TapeFlag = "TBC20TAPE" # tape后缀
    global TapeFlagSize = 9

    def main(tape: hex):
        tapeSize = Size(tape)
        suffix = tape.Slice(tapeSize - TapeFlagSize, -1)
        EqualVerify(suffix, TapeFlag)
```

合约的构造函数、公开函数、私有函数和导入后合并的 Library 函数都可以读取
这些常量。常量不能重新赋值，也不能被参数、局部变量、解构目标或
循环变量遮蔽。`global` 不允许出现在 Library 或函数体中。

全局常量名必须唯一，不能与合约或合并后的库中的函数、结构体重名。
常量替换只针对值表达式中的裸标识符，不会改写函数调用名、方法名或字段名。例如声明 `global Size = 9` 后，`Size` 表示常量
`9`，而 `Size(data)` 仍表示对内建函数 `Size` 的调用。

合约级全局常量的示例和测试命令见[全局常量回归测试](../test/global_constants/README.md)。

### 1.4 库定义
```
library ::= "Library" library_name ":" NEWLINE INDENT [lib_member]+ DEDENT
library_name ::= IDENTIFIER ["." IDENTIFIER]*
lib_member ::= function | struct
```

库以关键字 `Library` 开始，后跟库名称。名称可以用点分隔，如 `std.p2pkh`。库块内只允许 `def` 和 `Struct`，**禁止**构造函数 (`__init__`) 和入口函数 (`main`)。

库函数在编译期被**合并到导入它的用户合约**中，作为可被 `main` 调用的私有函数。它们不出现在输出的 ABI 中。

[标准 P2PKH 库](../stdlib/std/p2pkh.ct) 的 `verifyP2PKH` 接收签名、公钥和期望的公钥哈希。宿主合约把 `self.pubKeyHash` 显式传给库函数。

**示例**

```python
# stdlib/std/p2pkh.ct
Library std.p2pkh:

    def verifyP2PKH(signature: hex, pubKey: hex, pubKeyHash: hex):
        EqualVerify(Hash160(pubKey.Clone()), pubKeyHash)
        result = CheckSig(signature, pubKey)
        return result
```

```python
# 用户合约
import std.p2pkh

Contract MyWallet:

    def main(signature: hex, pubKey: hex):
        ok = verifyP2PKH(signature, pubKey, self.pubKeyHash)
        return ok
```

## 2. 数据结构

### 2.1 结构体定义
```
struct ::= "Struct" IDENTIFIER ":" NEWLINE INDENT [field]+ DEDENT

field ::= IDENTIFIER ":" (field_type | compound_type) NEWLINE
field_type ::= IDENTIFIER ["[" NUMBER "]"]
```

结构体字段必须声明类型。结构体中的数组长度使用数字字面量，如 `int[3]`。复合字段可以用 `{txid: hex32, vout: hex4}` 描述固定字节布局，子字段支持 `hexN` 和 `uint64[N]`，其中 `N` 为固定数字。

**示例**

```python
Struct Person:
    name: string
    age: int
    publicKey: hex
    walletAddress: address
```

## 3. 函数定义

### 3.1 普通函数
```
function ::= "def" IDENTIFIER "(" [parameter_list] ")" ["->" return_type] ":" block

parameter_list ::= parameter ["," parameter]*
parameter ::= IDENTIFIER ":" TYPE
return_type ::= TYPE | "{" TYPE ["," TYPE]* "}"
```

函数参数必须包含类型声明。普通函数名以 `_` 开头时为私有函数，库函数也按私有函数处理。函数参数和返回类型中如需写明数组长度，请用数字字面量，例如 `values: int[3]`。

**示例**

```python
def main(sig: hex, pubkey: hex):
    ok = CheckSig(sig, pubkey)
    return ok
```

### 3.2 构造函数
```
constructor ::= "def" "__init__" "(" [parameter_list] ")" ":" block
```

构造函数使用特殊名称 `__init__`。

**示例**

```python
def __init__(pubKeyH: hex20):
    self.pubKeyHash = pubKeyH
```

## 4. 语句

### 4.1 语句类型
```
statement ::= if_statement
           | for_statement
           | return_statement
           | assignment_statement
           | destructure_assignment
           | variable_declaration
           | expression_statement

block ::= NEWLINE INDENT [statement]* DEDENT
```

### 4.2 条件语句
```
if_statement ::= "if" expression ":" block ["else" ":" block]
```

**示例**

```python
if useSender:
    CheckSigVerify(sig, self.sender)
else:
    CheckSigVerify(sig, self.recipient)
```

对于运行时 `if/else`，只有能够正常到达汇合点的分支参与状态检查。编译器会整理分支中赋值的变量，再检查主栈和副栈的布局是否兼容。如果某个运行时值仅在一个分支被消费，另一个分支仍保留它，就可能导致合并失败。以大写 `Return` 终止的分支不会到达汇合点，因此不参与这些检查。

`else` 可以省略。条件为假的路径此时等价于一个空分支。对于运行时条件，能够正常到达汇合点的真分支必须保持与入口兼容的主栈、副栈和入口可见编译器存储状态。

```python
if needsCheck:
    Verify(condition.Clone())

Return condition
```

### 4.3 返回语句
```
return_statement ::= "Return" expression NEWLINE
                   | "return" expression NEWLINE
```

编译字节码时，小写 `return` 保留表达式结果，常用于私有函数返回值。大写 `Return` 还会发出 `OP_RETURN`。若最终 `OP_RETURN` 前使用部署占位符，其字节长度必须能在编译期确定，例如在构造函数中用 `hex20` 参数绑定公钥哈希。

`ast` 命令对小写 `return` 只接受现有变量名或由变量名组成的大括号列表，例如 `return result` 或 `return {a, b}`。要兼容两种执行方式，先将表达式结果赋给变量，再用小写 `return` 返回该变量。

### 4.4 赋值语句
```
assignment_statement ::= (IDENTIFIER | field_access | index_access) "=" expression NEWLINE

field_access ::= expression "." IDENTIFIER
```

**示例**

```python
def main(values: int[2]):
    x = values[0]
    values[1] = values[1] + 1
    Return x + values[1]
```

### 4.5 变量声明
```
variable_declaration ::= IDENTIFIER ":" (IDENTIFIER | compound_type | fixed_uint64) ["=" expression] NEWLINE
                       | IDENTIFIER ":" IDENTIFIER "[" [expression] "]" ["=" array_literal] NEWLINE
fixed_uint64 ::= "uint64" "[" NUMBER "]"
```

**示例**

```python
count: int
name: string = "default"
btcAddress: address = "1BoatSLRHtKNngkdXEeobR76b53LETtpyT"
```

### 4.6 定长数组和循环

普通局部数组可用 `values: int[3] = [1, 2, 3]` 初始化，长度可以使用编译期可求值的表达式。局部 `uint64[N]` 按固定布局的单个变量处理，`N` 必须是数字字面量。字节码编译时，普通数组的下标必须可在编译期求值，循环展开后可以用循环变量作下标。

`Range(stop)`、`Range(start, stop)` 和 `Range(start, stop, step)` 的参数均需在编译期确定。默认起点为 0，默认步长为 1。区间不含终点，步长可为负数，不能为零。

```python
Contract Sum:
    def main(values: int[3]):
        total: int = 0
        for i in Range(3):
            total = total + values[i]
        Return total
```

## 5. 表达式

### 5.1 表达式类型
```
expression ::= binary_expression
            | unary_expression
            | primary_expression

primary_expression ::= IDENTIFIER
                    | literal
                    | function_call
                    | method_call
                    | field_access
                    | index_access
                    | array_literal
                    | brace_expression
                    | "(" expression ")"

literal ::= NUMBER | HEX | STRING | ADDRESS
```

**字面量类型说明**

- `NUMBER` 表示无符号的十进制数字序列。`-10` 由一元负号和 `10` 组成。
- `HEX` 表示十六进制字面量，如 `0xabcd`、`0x1234`。
- `STRING` 表示字符串字面量，如 `"hello"`、`"世界"`。
- `bool` 值使用 `1` 或 `0`。`true` 和 `false` 会被词法分析器识别为标识符。
- `ADDRESS` 表示地址字面量。词法分析器只把以 `1` 开头且由 34 个 Base58 字符组成的字符串识别为 P2PKH 地址。

**示例**

```python
p2pkhAddr: address = "1BoatSLRHtKNngkdXEeobR76b53LETtpyT"
```

### 5.2 函数调用
```
function_call ::= IDENTIFIER "(" [argument_list] ")"

argument_list ::= expression ["," expression]*
```

**示例**

```python
CheckSig(sig, pubkey)
Sha256(data)
EqualVerify(hash1, hash2)
```

### 5.3 方法调用和字段访问
```
method_call ::= expression "." IDENTIFIER "(" [argument_list] ")"

field_access ::= expression "." IDENTIFIER
```

以下写法展示了嵌套字段访问和方法调用。
```python
user.address.city
user.name.Clone()
```

### 5.4 二元运算
```
binary_expression ::= expression binary_operator expression

binary_operator ::= "+" | "-" | "*" | "/"
                 | "==" | "!=" | "<" | ">" | "<=" | ">="
```

优先级从高到低依次为乘除、加减、大小比较、相等与不等比较。同一优先级的运算符左结合。当前解释器用 `Mod(a, b)` 求余，不支持 `%` 运算符。

### 5.5 一元运算
```
unary_expression ::= unary_operator expression

unary_operator ::= "-"
```

## 6. 词法元素

字符串以外的 `#` 开始行注释。`import` 在词法分析前单独展开，必须独占一行，详见[模板库系统](../project_doc/LIBRARY_TEMPLATE_SYSTEM.md)。

### 6.1 关键字
```
keywords ::= "Contract" | "Library" | "global" | "def" | "Struct"
           | "if" | "else" | "Return" | "return" | "for" | "in"
```

### 6.2 标识符和字面量
```
IDENTIFIER ::= [_a-zA-Z][_a-zA-Z0-9]*
NUMBER ::= [0-9]+
HEX ::= ("0x" | "0X") [0-9a-fA-F]+
STRING ::= '"' [^"]* '"'
ADDRESS ::= '"1' [1-9A-HJ-NP-Za-km-z]{33} '"'
TYPE ::= IDENTIFIER ["[" [NUMBER] "]"]  // 函数参数和返回类型，如 int, string, hex, bool, address
```

### 6.3 操作符和分隔符
```
operators ::= "=" | "==" | "!=" | "<" | ">" | "<=" | ">="
           | "+" | "-" | "*" | "/" | "->"

delimiters ::= "(" | ")" | "[" | "]" | "{" | "}" | ":" | "," | "."
```

### 6.4 缩进和换行
换行产生 `NEWLINE`。缩进增加时，词法分析器产生 `INDENT`，缩进减少时产生相应数量的 `DEDENT`。

## 7. 所有权系统

### 7.1 所有权规则
- 运行时栈值被传给消耗型函数、参与运算或转移给其他变量后，不能再沿用原来的值。编译期常量不占用运行时栈槽。
- `self.field` 这类部署占位符可以多次引用，无需 `.Clone()`。
- 运行时值需要重复消费时，首次消费前先用 `.Clone()` 创建副本。
- 结构体字段和数组元素单独追踪。消费一个字段后，同一结构体中的其他字段仍然可用。
- `Size(x)` 仅读取长度。`SetAlt` 和 `SetMain` 改变栈位置，也保留变量的所有权。

### 7.2 克隆语法
```
clone_expression ::= expression "." "Clone" "(" ")"
```

**示例**

```python
original_value = Push(42)
cloned_value = original_value.Clone()
# original_value 仍然可用
```

### 7.3 内置函数
- `variable.Clone()` 创建变量的副本。
- `SetAlt(variable)` 将变量移动到副栈，保留变量的所有权。
- `SetMain(variable)` 将变量从副栈移动到主栈，保留变量的所有权。
- `Size(value)` 读取字节长度，保留输入值。
- `CheckSig`、`Sha256` 等消耗型函数会消费传入的运行时值。

### 7.4 所有权系统示例

**局部变量的所有权转移**

```python
def main(data: hex):
    first = Sha256(data.Clone())
    second = Hash160(data)
    # 如果第一行直接消费 data，第二行将无法再次使用它。
    Return Cat(first, second)
```

**合约成员可以多次使用**

```python
def main(sig1: hex, sig2: hex):
    CheckSigVerify(sig1, self.pubKey)
    ok = CheckSig(sig2, self.pubKey)
    return ok
```

**主副栈之间移动变量**

```python
def main(data: hex):
    SetAlt(data)
    SetMain(data)
    Return Sha256(data)
```

## 8. 大括号语法糖 ({} 语法)

### 8.1 语法定义
```
brace_expression ::= "{" [expression_list] "}"
destructure_assignment ::= "{" identifier_list "}" "=" expression NEWLINE
```

### 8.2 用途和语义

#### 8.2.1 多返回值解构

函数可以用大括号返回多个值，调用方按顺序解构。

```python
Contract PairExample:
    def _pair(a: int, b: int) -> {int, int}:
        return {a, b}

    def main(x: int, y: int):
        {left, right} = _pair(x, y)
        Return left + right
```

#### 8.2.2 结构体字面量

按字段的声明顺序提供初始值。

```python
Contract PointExample:
    Struct Point:
        x: int
        y: int

    def main():
        p: Point = {10, 20}
        Return p.x + p.y
```
