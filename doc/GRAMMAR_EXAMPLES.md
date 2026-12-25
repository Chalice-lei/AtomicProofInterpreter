# 语法示例文档

以下示例演示 `.ct` 语法、栈值的所有权和库调用。将每个完整合约单独保存为一个 `.ct` 文件，用 `./build/bin/utxo_Interpreter compile 文件名.ct` 编译。第 3 节还演示如何对照字节码和 AST 的执行结果。AST 解释器支持的语法和内置函数是编译器的子集，参见[语法规范](GRAMMAR_SPECIFICATION.md)和[内置函数说明](BUILTIN_FUNCTION_DOC.md)。

示例只演示所列检查，完整业务还需约束交易输入、输出及状态变化。

## 1. 基础合约示例

### 1.1 简单的身份验证合约
```python
Contract IdentityContract:

    Struct UserInfo:
        name: string
        pubkey: hex
        age: int

    def __init__(admin_key: hex):
        self.admin = admin_key

    def verify_user(user: UserInfo, signature: hex) -> bool:
        key = user.pubkey
        EqualVerify(key.Clone(), self.admin)
        Delete(user.name)
        Delete(user.age)
        ok = CheckSig(signature, key)
        return ok
```

**说明**

- 定义了结构体 `UserInfo` 包含用户基本信息
- 构造函数初始化管理员公钥
- 先比较管理员公钥，再按 `CheckSig(签名, 公钥)` 的顺序验签

本例逐个处理了 `user` 的字段。当前预分析器在只使用结构体字段时仍可能对整个参数报告 `Variable 'user' declared but not used`，编译仍会生成 JSON。

### 1.2 转账前的所有者和金额检查
```python
Contract TransferContract:

    def __init__(owner_pubkey: hex):
        self.owner = owner_pubkey

    def transfer(from_key: hex, amount: int, signature: hex) -> bool:
        EqualVerify(from_key.Clone(), self.owner)
        Verify(amount > 0)
        ok = CheckSig(signature, from_key)
        return ok
```

**说明**

- 先检查公钥和正数金额，再验证签名。此处省略了收款人和输出金额的绑定
- `EqualVerify` 使用公钥副本，原公钥留给 `CheckSig`

## 2. 结构体和字段访问示例

### 2.1 嵌套结构体示例
```python
Contract UserManagement:

    Struct Address:
        street: string
        city: string

    Struct User:
        age: int
        address: Address
        balance: int

    def process_user(user: User, city: string) -> bool:
        EqualVerify(user.address.city, city)
        Delete(user.address.street)
        Verify(user.age >= 18)
        positive = user.balance > 0
        return positive
```

**说明**

- 嵌套结构体定义（Address 嵌套在 User 中）
- 多层字段访问（`user.address.city`）
- 同一结构体中不同的字段可以各自消费一次
- `Delete` 显式清理未使用的字段

## 3. 表达式和运算示例

### 3.1 数学运算合约
```python
Contract MathOperations:

    def calculate(a: int, b: int, c: int) -> int:
        Verify(b.Clone() != 0)
        sum_result = a.Clone() + b.Clone()
        quotient = a / b.Clone()
        remainder = Mod(c.Clone(), b)
        result = sum_result * c - quotient + remainder
        return result
```

**说明**

- `Verify(b.Clone() != 0)` 检查除数，原值还要供加法、除法和取模使用。取余用 `Mod(c.Clone(), b)`。
- 计算 `result` 时先做乘法，再按从左到右的顺序执行减法和加法。

将合约保存为 `math.ct`，从仓库根目录运行。两个入口都应得到 `35`。将第二个参数改成 `0` 可验证除数检查失败的情况。

```bash
./build/bin/utxo_Interpreter run math.ct calculate 6 3 4
./build/bin/utxo_Interpreter ast math.ct calculate 6 3 4
```

## 4. 函数调用和方法调用示例

### 4.1 链式字段访问示例
```python
Contract ChainedAccess:

    Struct Config:
        value: int
        name: string

    Struct System:
        config: Config
        active: bool

    def __init__(initial_value: int):
        self.default_value = initial_value

    def process_system(sys: System) -> int:
        result: int
        Delete(sys.config.name)
        if sys.active:
            result = sys.config.value + self.default_value
        else:
            Delete(sys.config.value)
            result = Push(0)
        return result
```

**说明**

- 链式字段访问（`sys.config.value`）
- 结构体作为参数传递
- 分支共用的局部变量 `result` 在 `if` 之前声明，两个分支都为它赋值
- 条件判断中的字段访问

## 5. 组合检查示例

### 5.1 验证投票参数和签名
```python
Contract VotingContract:

    Struct Voter:
        pubkey: hex
        has_voted: bool

    Struct Proposal:
        id: int
        open: bool

    def cast_vote(voter: Voter, proposal: Proposal, choice: int, signature: hex) -> bool:
        Verify(proposal.open)
        Verify(proposal.id > 0)
        EqualVerify(voter.has_voted, 0)
        Verify(Or(choice.Clone() == 0, choice == 1))
        ok = CheckSig(signature, voter.pubkey)
        return ok
```

**说明**

- `Verify` 逐项检查提案状态和编号，`Or` 组合两个选项条件。
- 此例假设投票人和提案已由上游逻辑认证。单独使用这些解锁参数无法证明投票权或防止重复投票。

## 6. 所有权系统和特殊内置函数示例

### 6.1 所有权系统示例
```python
Contract OwnershipExample:

    Struct UserInfo:
        name: string
        age: int

    def _calculate(value1: int, value2: int) -> int:
        cloned_value1 = value1.Clone()
        result1 = value1 + value2
        result2 = cloned_value1 * 2
        total = result1 + result2
        return total

    def main(user: UserInfo, expected: string, offset: int) -> int:
        EqualVerify(user.name.Clone(), expected)
        Verify(Size(user.name) > 0)
        Delete(user.name)
        total = _calculate(user.age, offset)
        return total
```

**说明**

- 使用 `Clone()` 创建变量副本，避免所有权转移
- `user.name.Clone()` 用于比较，随后 `Size(user.name)` 只读取长度，原值仍可交给 `Delete`。
- 若直接用 `EqualVerify(user.name, expected)` 消费原值，下一行就无法再读取它。

### 6.2 特殊内置函数示例
```python
Contract StackOperations:

    def stack_management(data1: hex, data2: hex, data3: hex):
        SetAlt(data1)
        SetAlt(data2)
        SetMain(data2)
        SetMain(data1)
        joined = Cat(Cat(data1, data2), data3)
        return joined
```

**说明**

- `SetAlt()` 和 `SetMain()` 不会消耗变量的所有权
- `SetMain` 的参数必须在副栈上。这里按移入的逆序恢复，再用 `Cat` 拼接字节串。

## 7. 语法特性总结

### 7.1 支持的语法特性
1. 函数参数需要类型，局部变量可由赋值推断类型。函数可省略返回类型标注。
2. `Struct` 支持嵌套字段和定长数组。使用 `#` 写注释。
3. `if` / `else` 用于分支，`for i in Range(...)` 用于编译时展开的循环。
4. 所有库函数以及合约中以 `_` 开头的普通函数都按私有函数处理。数组参数可用数字字面量指定长度。

```python
Contract ArraySum:

    def _sum(values: int[3]):
        acc: int = 0
        for i in Range(3):
            acc = acc + values[i]
        return acc

    def main(values: int[3]):
        Return _sum(values)
```

将上例保存为 `sum.ct`。可以用 `ast` 的 `--param` 逐项传入数组元素，下列命令返回 `6`。

```bash
./build/bin/utxo_Interpreter ast sum.ct main \
  --param 'values[0]=1' --param 'values[1]=2' --param 'values[2]=3'
```

### 7.2 语法限制

- 数组下标、数组尺寸和循环次数必须在编译时确定。没有 `while` 循环。
- 编译字节码时可用 `And`、`Or`、`Not` 等内置函数。需要按条件决定是否计算某个表达式时使用 `if`。
- 展开导入后，每个编译单元只能有一个 `Contract`。库块要排在它之前。

### 7.3 所有权系统重要提醒

- 对运行时变量、结构体字段或数组元素执行消耗操作前，若还需原值，请先对它调用 `.Clone()`。
- `Size` 保留输入。移动栈位置的 `SetAlt`、`SetMain` 也保留变量的所有权。
- `self.field` 表示部署时绑定的占位符，允许多次引用。

### 7.4 合约成员变量与局部变量
```python
Contract OwnershipComparison:

    def __init__(initial_value: int):
        self.member_value = initial_value

    def demonstrate_difference(local_value: int) -> int:
        result1 = self.member_value + 10
        result2 = self.member_value * 2
        result3 = self.member_value - 5

        local_result1 = local_value.Clone() + 10
        local_result2 = local_value.Clone() * 2
        local_result3 = local_value - 5

        total = result1 + result2 + result3 + local_result1 + local_result2 + local_result3
        return total
```

## 8. 库 (Library) 与模板复用

### 8.1 定义一个库模板

库文件包含函数和结构体，不能定义 `main` 或构造函数。[标准 P2PKH 库](../stdlib/std/p2pkh.ct) 由调用方传入期望的公钥哈希。

```python
# stdlib/std/p2pkh.ct — P2PKH 标准验证库
Library std.p2pkh:

    def verifyP2PKH(signature: hex, pubKey: hex, pubKeyHash: hex):
        EqualVerify(Hash160(pubKey.Clone()), pubKeyHash)
        result = CheckSig(signature, pubKey)
        return result
```

**说明**

- 库名 `std.p2pkh` 对应标准库目录下的 `std/p2pkh.ct`
- `verifyP2PKH` 接收签名、公钥和期望的 20 字节公钥哈希。
- `Hash160` 使用公钥副本，原公钥留给 `CheckSig`。

### 8.2 在用户合约中使用库

```python
import std.p2pkh

Contract MyWallet:
    def main(signature: hex, pubKey: hex):
        ok = verifyP2PKH(signature, pubKey, self.pubKeyHash)
        return ok
```

**说明**

- `import std.p2pkh` 将库的源码内联展开到用户文件
- 编译器自动将库函数合并到合约内部，用户可直接按名称调用
- `self.pubKeyHash` 是宿主合约提供的占位符，作为第三个实参传入。
- 库函数在调用点内联，输出的 ABI 只包含宿主的公共函数 `main`。
- 小写 `return` 保留验签结果。`lock.asm` 中可看到 `OP_DUP OP_HASH160 <self.pubKeyHash> OP_EQUALVERIFY OP_CHECKSIG`。

### 8.3 包含结构体的库

```python
Library my.utils:

    Struct Limits:
        minimum: int
        maximum: int

    def inRange(value: int, bounds: Limits):
        valid = And(value.Clone() >= bounds.minimum, value <= bounds.maximum)
        return valid

Contract Example:

    def main(value: int, bounds: Limits):
        Return inRange(value, bounds)
```

上面将库和合约写在同一文件中。也可以把 `Library` 部分保存为同目录下的 `utils.ct`，在合约文件开头写 `import "./utils.ct"`。

**说明**

- 库可同时导出函数和结构体
- 库结构体与用户合约结构体合并到同一命名空间
- 函数或结构体重名时编译会报错

### 8.4 编译命令

将第 8.2 节的用户合约保存为仓库根目录下的 `my_wallet.ct`，从根目录运行以下命令。

```bash
APC_STDLIB_PATH="$PWD/stdlib" ./build/bin/utxo_Interpreter compile my_wallet.ct
```

当前目录会生成 `my_wallet.json`。更多导入方式和路径优先级见[模板库系统](../project_doc/LIBRARY_TEMPLATE_SYSTEM.md)。
