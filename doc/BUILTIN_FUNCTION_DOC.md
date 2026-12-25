# 内置函数参考文档

本文介绍编译器支持的内置函数及其栈行为。没有 `Contract` 声明的示例是函数体片段，请按注释准备变量和初始栈。

`ast` 直接求值，支持的函数见 [BuiltinRuntime](../src/interpreter/builtin_runtime.cpp) 和 [ASTInterpreter](../src/interpreter/ast_interpreter.cpp)。以下是选择执行入口时常见的差异。

| 用途 | 字节码路径 | AST 路径 |
|---|---|---|
| RIPEMD-160 | `Rmd160` 或 `Ripemd160` | `Ripemd160` |
| 小于等于、大于等于 | `LessOrEqual`、`GreaterOrEqual` | `LessThanOrEqual`、`GreaterThanOrEqual`。两条路径都可写 `<=`、`>=` |
| 位移、最值和区间 | `Lshift`、`Rshift`、`Min`、`Max`、`Within` | 暂未提供这些函数 |
| 其他内置调用 | `And`、`Or`、`Split`、`Pop` | 暂未提供这些函数 |
| 数字与字节串转换 | 本地模拟器的两个转换指令按大端序处理 | 按小端脚本数处理，详见第十一节 |

## 一、加密函数

### 1. Rmd160
- **函数名（Function Name）**：Rmd160
- **描述（Short Description）**：计算输入字节数组的RIPEMD160哈希值。
- **参数（Parameters）**：
  - `input_data`
    - 类型（Type）：BYTES
    - 是否可选（Optional/Required）：Required
    - 用途：待计算哈希的原始数据
    - 默认值：无
- **返回值（Returns）**：
  - 类型：BYTES（长度固定为20字节）
  - 含义：输入数据的RIPEMD160哈希结果
- **使用示例（Example）**：  
  ```python
  input_bytes: hex = 0x1234567890
  result = Rmd160(input_bytes)
  ```  

### 2. Sha1
- **函数名（Function Name）**：Sha1
- **描述（Short Description）**：计算输入字节数组的SHA1哈希值。
- **参数（Parameters）**：
  - `input_data`
    - 类型（Type）：BYTES
    - 是否可选（Optional/Required）：Required
    - 用途：待计算哈希的原始数据
    - 默认值：无
- **返回值（Returns）**：
  - 类型：BYTES（长度固定为20字节）
  - 含义：输入数据的SHA1哈希结果
- **使用示例（Example）**：
  ```python
  input_bytes: hex = 0x1234567890
  result = Sha1(input_bytes)
  ```  

### 3. Sha256
- **函数名（Function Name）**：Sha256  
- **描述（Short Description）**：计算输入字节数组的SHA256哈希值。    
- **参数（Parameters）**：
  - `input_data`
    - 类型（Type）：BYTES
    - 是否可选（Optional/Required）：Required
    - 用途：待计算哈希的原始数据
    - 默认值：无
- **返回值（Returns）**：
  - 类型：BYTES（长度固定为32字节）
  - 含义：输入数据的SHA256哈希结果
- **使用示例（Example）**：
  ```python
  input_bytes: hex = 0x1234567890
  result = Sha256(input_bytes)
  ```  

### 4. Hash160
- **函数名（Function Name）**：Hash160  
- **描述（Short Description）**：对输入字节数组执行SHA256后接RIPEMD160的组合哈希计算。   
- **参数（Parameters）**：  
  - `input_data`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：待计算组合哈希的原始数据 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：BYTES（长度固定为20字节）  
  - 含义：输入数据经SHA256+RIPEMD160计算后的哈希结果     
- **使用示例（Example）**：  
  ```python
  input_bytes: hex = 0x1234567890
  result = Hash160(input_bytes)
  ```  

### 5. Hash256
- **函数名（Function Name）**：Hash256  
- **描述（Short Description）**：对输入字节数组执行两次SHA256哈希计算。    
- **参数（Parameters）**：  
  - `input_data`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：待计算双重SHA256的原始数据 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：BYTES（长度固定为32字节）  
  - 含义：输入数据经两次SHA256计算后的哈希结果  
- **使用示例（Example）**：  
  ```python
  input_bytes: hex = 0x1234567890
  result = Hash256(input_bytes)
  ```  

### 6. PartialHash

`PartialHash(suffix, partHash, totalBytes)` 接收三个字节串，编译为 `OP_PARTIAL_HASH`，返回 32 字节摘要。`suffix` 是消息后缀，`totalBytes` 表示完整消息的字节数。`run` 按无符号小端序读取长度，最多取前 8 字节，`ast` 按脚本数解码。

- `partHash` 为空时，长度必须等于后缀长度。此时返回 `SHA256(suffix)`。
- `partHash` 为 32 字节时，总长度不能小于后缀长度。两条执行路径都将总长度减去后缀长度，得到前缀长度。将前缀长度编码成 8 字节小端序，再计算 `SHA256(partHash || 前缀长度 || suffix)`。`||` 表示字节拼接。
- 其他长度的 `partHash` 会触发运行错误。

非空分支只模拟组合计算，不能用来验证从 SHA-256 中间状态续算的结果。

## 二、签名验证函数

### 1. CheckSig

`CheckSig(signature, publicKey)` 依次消费签名和公钥两个字节串，返回布尔值。

```python
Contract SigProbe:
    def main(sig: hex, key: hex):
        Return(CheckSig(sig, key))
```

将示例保存为 `SigProbe.ct` 后，可用下列命令分别测试真假两个分支。示例字节串仅用于演示，结果由 `--bvm` 指定。

```bash
./build/bin/utxo_Interpreter ast SigProbe.ct main 0x1234 0x5678 --bvm checkSigResult=true
./build/bin/utxo_Interpreter ast SigProbe.ct main 0x1234 0x5678 --bvm checkSigResult=false
```

### 2. CheckSigVerify

`CheckSigVerify(signature, publicKey)` 与 `CheckSig` 使用相同的参数。检查成功时不留下返回值，失败时终止执行。

### 3. MultiSig

`MultiSig(signatures, publicKeys)` 接受两个字节串，返回布尔值。编译器直接生成 `OP_CHECKMULTISIG`，不会将两段序列化数据展开成多签所需的栈布局。

### 4. MultiSigVerify

`MultiSigVerify(signatures, publicKeys)` 生成 `OP_CHECKMULTISIGVERIFY`，检查成功时没有返回值，失败时终止执行。

### 各执行模式的验签行为

| 模式 | 单签 | 多签 |
|---|---|---|
| `ast` | 按顺序查找 `checkSigResult`、`signatureValid` | 按顺序查找 `multiSigResult`、`signatureValid`、`checkSigResult` |
| `run` | CLI 未设置验签回调，执行到验签指令时会报错 | 模拟器尚未实现，执行时报错 |
| `debug` | 模拟器未设置回调时默认通过 | 模拟器尚未实现，执行时报错 |

`ast` 找不到对应字段时会报错。这些字段只控制模拟结果，不属于 [BVM 交易元数据](BUILTIN_OBJECT_DOC.md)。调试成功也不能证明签名有效。

通过 C++ 调用 [BytecodeRunner](../src/interpreter/bytecode_runner.h) 时可设置 `BytecodeRunOptions::checkSigCallback`。模拟器传入去掉末字节的签名、公钥和交易上下文中的 `inputsHash`（缺失时为空）。调用方需自行确定待验签的交易摘要。

## 三、单操作数算术运算函数

### 1. Inc
- **函数名（Function Name）**：Inc  
- **描述（Short Description）**：对输入整数执行加1操作并返回结果。  
- **参数（Parameters）**：  
  - `x`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：待加1的整数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：输入整数加1后的结果   
- **使用示例（Example）**：  
  ```python
  a: int = 5
  result = Inc(a)   # 结果：6
  ```  

### 2. Dec
- **函数名（Function Name）**：Dec  
- **描述（Short Description）**：对输入整数执行减1操作并返回结果。  
- **参数（Parameters）**：  
  - `x`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：待减1的整数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：输入整数减1后的结果   
- **使用示例（Example）**：  
  ```python
  a: int = 5
  result = Dec(a)   # 结果：4
  ```  

### 3. Neg
- **函数名（Function Name）**：Neg  
- **描述（Short Description）**：对输入整数取相反数并返回结果。  
- **参数（Parameters）**：  
  - `x`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：待取相反数的整数
    - 默认值：无  
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：输入整数的相反数    
- **使用示例（Example）**：  
  ```python
  a: int = 5
  result = Neg(a)   # 结果：-5
  ```  

### 4. Abs
- **函数名（Function Name）**：Abs  
- **描述（Short Description）**：对输入整数取绝对值并返回结果。   
- **参数（Parameters）**：  
  - `x`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：待取绝对值的整数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：输入整数的绝对值   
- **使用示例（Example）**：  
  ```python
  a: int = -5
  result = Abs(a)   # 结果：5
  ```  

### 5. Not
- **函数名（Function Name）**：Not  
- **描述（Short Description）**：对输入整数执行逻辑非操作，返回布尔值。   
- **参数（Parameters）**：  
  - `x`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：待执行逻辑非的整数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：输入为0时返回`1`，否则返回`0`
- **使用示例（Example）**：  
  ```python
  a: int = 5
  result = Not(a)   # 结果：0
  ```  

### 6. ZeroNotEqual
- **函数名（Function Name）**：ZeroNotEqual  
- **描述（Short Description）**：判断输入整数是否不等于0，返回布尔值。  
- **参数（Parameters）**：  
  - `x`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：待判断的整数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：输入非0时返回`1`，输入为0时返回`0` 
- **使用示例（Example）**：  
  ```python
  a: int = 0
  result = ZeroNotEqual(a)   # 结果：0
  ```  

## 四、双操作数算术运算函数

### 1. Add
- **函数名（Function Name）**：Add  
- **描述（Short Description）**：计算两个整数的和并返回结果。  
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个加数  
    - 默认值：无
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个加数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：两个输入整数的和   
- **使用示例（Example）**：  
  ```python
  a: int = 2
  b: int = 3
  result = Add(a, b)   # 结果：5
  ```  

### 2. Sub
- **函数名（Function Name）**：Sub  
- **描述（Short Description）**：计算第一个整数减去第二个整数的差并返回结果。    
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：被减数  
    - 默认值：无
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：减数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：`a - b`的计算结果  
- **使用示例（Example）**：  
  ```python
  a: int = 5
  b: int = 3
  result = Sub(a, b)   # 结果：2
  ```  

### 3. Mul
- **函数名（Function Name）**：Mul  
- **描述（Short Description）**：计算两个整数的乘积并返回结果。   
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个乘数  
    - 默认值：无
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个乘数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：两个输入整数的乘积    
- **使用示例（Example）**：  
  ```python
  a: int = 2
  b: int = 3
  result = Mul(a, b)   # 结果：6
  ```  

### 4. Div
- **函数名（Function Name）**：Div  
- **描述（Short Description）**：计算第一个整数除以第二个整数的商并返回结果。   
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：被除数  
    - 默认值：无
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：除数（不能为0）  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：`a`除以`b`的商（整数部分）    
- **使用示例（Example）**：  
  ```python
  a: int = 10
  b: int = 2
  result = Div(a, b)   # 结果：5
  ```  

### 5. Mod
- **函数名（Function Name）**：Mod  
- **描述（Short Description）**：计算第一个整数除以第二个整数的余数并返回结果。   
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：被除数  
    - 默认值：无
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：除数（不能为0） 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：`a`除以`b`的余数  
- **使用示例（Example）**：  
  ```python
  a: int = 10
  b: int = 3
  result = Mod(a, b)   # 结果：1
  ```  

## 五、位移运算函数

### 1. Lshift
- **函数名（Function Name）**：Lshift  
- **描述（Short Description）**：将第一个整数按第二个整数指定的位数左移并返回结果。  
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：待左移的整数  
    - 默认值：无
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：移位位数（必须≥0）
    - 默认值：无  
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：`a`左移`b`位后的结果  
- **使用示例（Example）**：  
  ```python
  a: int = 4
  b: int = 2
  result = Lshift(a, b)   # 结果：16
  ```  

### 2. Rshift
- **函数名（Function Name）**：Rshift  
- **描述（Short Description）**：将第一个整数按第二个整数指定的位数右移并返回结果。   
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：待右移的整数 
    - 默认值：无 
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：移位位数（必须≥0） 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：`a`右移`b`位后的结果  
- **使用示例（Example）**：  
  ```python
  a: int = 8
  b: int = 3
  result = Rshift(a, b)   # 结果：1
  ```  

## 六、非数值比较函数

### 1. Equal
- **函数名（Function Name）**：Equal  
- **描述（Short Description）**：判断两个字节数组是否相等，返回布尔值。   
- **参数（Parameters）**：  
  - `bytes1`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个待比较的字节数组  
    - 默认值：无
  - `bytes2`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个待比较的字节数组  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：两个字节数组完全相同时返回`1`，否则返回`0`
- **使用示例（Example）**：  
  ```python
  a: string = "hello"
  b: string = "hello"
  result = Equal(a, b)   # 结果：1
  ```  

### 2. EqualVerify
- **函数名（Function Name）**：EqualVerify  
- **描述（Short Description）**：判断两个字节数组是否相等，不相等则终止执行。    
- **参数（Parameters）**：  
  - `bytes1`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个待比较的字节数组  
    - 默认值：无
  - `bytes2`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个待比较的字节数组 
    - 默认值：无 
- **返回值（Returns）**：无   
- **使用示例（Example）**：  
  ```python
  # 相等的情况（正常执行）
  a: string = "hello"
  b: string = "hello"
  EqualVerify(a, b)  # 无输出，继续执行

  # 不相等的情况（抛出异常并终止）
  c: string = "hello"
  d: string = "world"
  EqualVerify(c, d)  # 终止执行
  ```  

## 七、数值比较函数

### 1. NumEqual
- **函数名（Function Name）**：NumEqual  
- **描述（Short Description）**：判断两个整数是否相等，返回布尔值。    
- **参数（Parameters）**：  
  - `num1`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个待比较的整数  
    - 默认值：无
  - `num2`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个待比较的整数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：两个整数数值相同时返回`1`，否则返回`0`
- **使用示例（Example）**：  
  ```python
  a: int = 5
  b: int = 5
  result = NumEqual(a, b)   # 结果：1
  ```  

### 2. NumEqualVerify
- **函数名（Function Name）**：NumEqualVerify  
- **描述（Short Description）**：判断两个整数是否相等，不相等则终止执行。    
- **参数（Parameters）**：  
  - `num1`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个待比较的整数  
    - 默认值：无
  - `num2`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个待比较的整数  
    - 默认值：无
- **返回值（Returns）**：无      
- **使用示例（Example）**：  
  ```python
  # 相等的情况（正常执行）
  a: int = 5
  b: int = 5
  NumEqualVerify(a, b)  # 无输出，继续执行

  # 不相等的情况（抛出异常并终止）
  c: int = 5
  d: int = 3
  NumEqualVerify(c, d)  # 终止执行
  ```  

### 3. NumNotEqual
- **函数名（Function Name）**：NumNotEqual  
- **描述（Short Description）**：判断两个整数是否不相等，返回布尔值。  
- **参数（Parameters）**：  
  - `num1`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个待比较的整数  
    - 默认值：无
  - `num2`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个待比较的整数
    - 默认值：无  
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：两个整数数值不同时返回`1`，否则返回`0`    
- **使用示例（Example）**：  
  ```python
  a: int = 5
  b: int = 3
  result = NumNotEqual(a, b)   # 结果：1
  ```  

### 4. LessThan
- **函数名（Function Name）**：LessThan  
- **描述（Short Description）**：判断第一个整数是否小于第二个整数，返回布尔值。   
- **参数（Parameters）**：  
  - `num1`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：比较中的左操作数（被比较数） 
    - 默认值：无 
  - `num2`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：比较中的右操作数（比较数） 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：`num1 < num2`成立时返回`1`，否则返回`0`    
- **使用示例（Example）**：  
  ```python
  a: int = 3
  b: int = 5
  result = LessThan(a, b)    # 结果：1
  ```  

### 5. GreaterThan
- **函数名（Function Name）**：GreaterThan  
- **描述（Short Description）**：判断第一个整数是否大于第二个整数，返回布尔值。    
- **参数（Parameters）**：  
  - `num1`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：比较中的左操作数（被比较数） 
    - 默认值：无 
  - `num2`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：比较中的右操作数（比较数）
    - 默认值：无  
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：`num1 > num2`成立时返回`1`，否则返回`0`    
- **使用示例（Example）**：  
  ```python
  a: int = 5
  b: int = 3
  result = GreaterThan(a, b)   # 结果：1
  ```  

### 6. LessOrEqual
- **函数名（Function Name）**：LessOrEqual  
- **描述（Short Description）**：判断第一个整数是否小于等于第二个整数，返回布尔值。  
- **参数（Parameters）**：  
  - `num1`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：比较中的左操作数（被比较数）
    - 默认值：无  
  - `num2`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：比较中的右操作数（比较数）
    - 默认值：无  
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：`num1 <= num2`成立时返回`1`，否则返回`0`     
- **使用示例（Example）**：  
  ```python
  a: int = 3
  b: int = 5
  result = LessOrEqual(a, b)   # 结果：1
  ```  

### 7. GreaterOrEqual
- **函数名（Function Name）**：GreaterOrEqual  
- **描述（Short Description）**：判断第一个整数是否大于等于第二个整数，返回布尔值。    
- **参数（Parameters）**：  
  - `num1`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：比较中的左操作数（被比较数）
    - 默认值：无  
  - `num2`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：比较中的右操作数（比较数）
    - 默认值：无  
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：`num1 >= num2`成立时返回`1`，否则返回`0`     
- **使用示例（Example）**：  
  ```python
  a: int = 5
  b: int = 3
  result = GreaterOrEqual(a, b)   # 结果：1
  ```  

## 八、最值函数

### 1. Min
- **函数名（Function Name）**：Min  
- **描述（Short Description）**：返回两个整数中的较小值。    
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个待比较的整数
    - 默认值：无  
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个待比较的整数 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：两个输入整数中的较小值      
- **使用示例（Example）**：  
  ```python
  a: int = 3
  b: int = 5
  result= Min(3, 5)    # 结果：3
  ```  

### 2. Max
- **函数名（Function Name）**：Max  
- **描述（Short Description）**：返回两个整数中的较大值。  
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个待比较的整数 
    - 默认值：无 
  - `b`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个待比较的整数 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：两个输入整数中的较大值      
- **使用示例（Example）**：  
  ```python
  a: int = 3
  b: int = 5
  result = Max(3, 5)    # 结果：5
  ```  

## 九、范围检查函数

### 1. Within

`Within(num, min_val, max_val)` 判断整数 `num` 是否落在左闭右开区间 `[min_val, max_val)`。三个参数都为必填整数。满足 `min_val <= num < max_val` 时返回真，否则返回假。请使用 `run` 验证，`ast` 尚未实现该函数。

```ct
Contract CheckRange:
    def main(value: int):
        Return(Within(value, 3, 7))
```

输入 `3` 或 `5` 得到真，输入 `2` 或 `7` 得到假。

## 十、数据操作函数

### 1. Cat
- **函数名（Function Name）**：Cat  
- **描述（Short Description）**：将两个字节数组拼接为一个字节数组并返回。
- **参数（Parameters）**：  
  - `bytes1`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：拼接在前面的字节数组 
    - 默认值：无 
  - `bytes2`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：拼接在后面的字节数组 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：BYTES  
  - 含义：`bytes1`与`bytes2`拼接后的字节数组   
- **使用示例（Example）**：  
  ```python
  str1: string = "hello"
  str2: string = "world"
  result = Cat(str1, str2)  # 结果："helloworld"
  ```  

### 2. Split
- **函数名（Function Name）**：Split  
- **描述（Short Description）**：将字节数组按指定长度分割为两个字节数组并返回。  
- **参数（Parameters）**：  
  - `bytes_data`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：待分割的字节数组 
    - 默认值：无 
  - `n`  
    - 类型（Type）：INTEGER  
    - 是否可选（Optional/Required）：Required  
    - 用途：分割长度（必须≥0）
    - 默认值：无  
- **返回值（Returns）**：  
  - 类型：BYTES, BYTES  
  - 含义：第一个为`bytes_data`的前`n`个字节，第二个为剩余字节  
- **使用示例（Example）**：  
  ```python
  # 正常分割
  str1: string = "helloworld"
  {part1, part2} = Split(str1, 5)
  # 结果：part1 为 "hello"，part2 为 "world"

  # 分割长度为0
  str2: string = "test"
  {part1, part2} = Split(str2, 0)
  # 结果：part1: ""  part2: "test"

  # 分割长度为原数组长度
  str3: string = "test"
  {part1, part2} = Split(str3, 4)
  # 结果：part1: "test"  part2: ""
  ```  

### 3. Size
- **函数名（Function Name）**：Size  
- **描述（Short Description）**：返回输入字节数组的长度（字节数）。`Size` 保留原值，若不再需要该栈值，可用 `Delete` 清理。
- **参数（Parameters）**：  
  - `bytes_data`  
    - 类型（Type）：BYTES  
    - 是否可选（Optional/Required）：Required  
    - 用途：待计算长度的字节数组  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：INTEGER  
  - 含义：字节数组的长度（字节数）     
- **使用示例（Example）**：  
  ```python
  data = Push(0x01020304)
  length = Size(data)  # 4
  Delete(data)
  ``` 

## 十一、数字转换函数

### 1. NumToBin

`NumToBin(num, length)` 将整数转换为指定长度的字节串，长度不能为负。下表列出同一表达式在两个本地入口中的结果。

| 表达式 | `ast` | `run` |
|---|---|---|
| `NumToBin(10, 2)` | `0x0a00` | `0x000a` |
| `NumToBin(5, 4)` | `0x05000000` | `0x00000005` |
| `NumToBin(256, 1)` | 长度不足，执行失败 | `0x00`，只保留低字节 |

[AST 实现](../src/interpreter/builtin_runtime.cpp)按小端脚本数编码，扩展长度时把符号位放在最后一个字节。[字节码模拟器](../src/debugger/vm/bvm_simulator.cpp)的 `op_num2bin` 按大端顺序构造字节串。查看字节串时以十六进制输出为准，栈旁的 `int=` 是对该字节串的另一次数值解释。

### 2. BinToNum

`BinToNum(bytes_data)` 将字节串转换为整数。AST 对参数调用 `toScriptNum()`，模拟器的 `op_bin2num` 从第一个字节开始依次左移累加。

```ct
Contract Conversion:
    def main():
        Return(BinToNum(0x1234))
```

将合约保存为 `conversion.ct`，分别执行以下命令。预期 AST 返回 `13330`，字节码模拟器返回 `4660`。这些结果描述本仓库的本地执行行为。

```bash
./build/bin/utxo_Interpreter ast conversion.ct main
./build/bin/utxo_Interpreter run conversion.ct main
```

## 十二、逻辑运算

### 1. And
- **函数名（Function Name）**：And  
- **描述（Short Description）**：对两个布尔值执行逻辑与操作，返回结果。
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：BOOLEAN  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个布尔操作数  
    - 默认值：无
  - `b`  
    - 类型（Type）：BOOLEAN  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个布尔操作数 
    - 默认值：无 
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：`a`与`b`的逻辑与结果    
- **使用示例（Example）**：  
  ```python
  a: bool = 1
  b: bool = 0
  result = And(a, b)  # 结果：0
  ```  

### 2. Or
- **函数名（Function Name）**：Or  
- **描述（Short Description）**：对两个布尔值执行逻辑或操作，返回结果。  
- **参数（Parameters）**：  
  - `a`  
    - 类型（Type）：BOOLEAN  
    - 是否可选（Optional/Required）：Required  
    - 用途：第一个布尔操作数
    - 默认值：无  
  - `b`  
    - 类型（Type）：BOOLEAN  
    - 是否可选（Optional/Required）：Required  
    - 用途：第二个布尔操作数  
    - 默认值：无
- **返回值（Returns）**：  
  - 类型：BOOLEAN  
  - 含义：`a`与`b`的逻辑或结果    
- **使用示例（Example）**：  
  ```python
  a: bool = 1
  b: bool = 0
  result = Or(a, b)  # 结果：1
  ```

### 3. Verify
- **函数名（Function Name）**：Verify
- **描述（Short Description）**：消费一个布尔条件并生成 `OP_VERIFY`。编译器不判断条件真假；调试执行时，真值继续执行，假值终止执行。
- **参数（Parameters）**：
  - `condition`
    - 类型（Type）：BOOLEAN
    - 是否可选（Optional/Required）：Required
    - 用途：需要在执行时验证的条件
    - 默认值：无
- **返回值（Returns）**：无
- **使用示例（Example）**：
  ```python
  actual = Push(0x01)
  expected = Push(0x01)
  condition = Equal(actual, expected)
  Verify(condition)
  Return 1
  ```
- **字节码（Bytecode）**：参数会先移动到栈顶，随后生成 `OP_VERIFY`。参数已经在栈顶时不会生成额外的栈移动指令。

## 十三、其它内置函数

以下栈示例描述编译和字节码执行的行为。`ast` 在环境中记录变量状态，`Delete` 与 `Keep` 每次只接受一个参数。

### 1. SetAlt
- **函数名（Function Name）**：SetAlt
- **描述（Short Description）**：主栈与副栈可视为一个连续的线性存储空间。该函数仅将主栈中指定的目标变量从主栈移除，并划归至副栈中，主栈内其余元素的相对顺序保持不变。
- **参数（Parameters）**：
  - `variable`
    - 类型（Type）：任意类型
    - 是否可选（Optional/Required）：Required
    - 用途：主栈中的目标变量，该变量会被单独迁移至副栈
    - 默认值：无
- **返回值（Returns）**：
  - 类型：无返回值
  - 含义：仅调整主栈和副栈的元素构成（仅迁移指定变量），无具体返回内容
- **使用示例（Example）**：
  ```python
    # 主栈顶在右侧，副栈顶在左侧。初始主栈 [x, y, a, c, b]，副栈 [d, e]
    SetAlt(a)
    # 移动后主栈 [x, y, c, b]，副栈 [a, d, e]
  ```

### 2. SetMain
- **函数名（Function Name）**：SetMain
- **描述（Short Description）**：主栈与副栈可视为一个连续的线性存储空间。该函数仅将副栈中指定的目标变量从副栈移除，并划归至主栈栈顶，副栈内其余元素的相对顺序保持不变。
- **参数（Parameters）**：
  - `variable`
    - 类型（Type）：任意类型
    - 是否可选（Optional/Required）：Required
    - 用途：副栈中的目标变量，该变量会被单独迁移至主栈栈顶
    - 默认值：无
- **返回值（Returns）**：
  - 类型：无返回值
  - 含义：仅调整主栈和副栈的元素构成（仅迁移指定变量），无具体返回内容
- **使用示例（Example）**：
  ```python
    # 初始状态：主栈[ x, y ]，副栈[ a, c, b, d, e ]（a 为副栈顶）
    SetMain(b)
    # 执行后：主栈[ x, y, b ]，副栈[ a, c, d, e ]
  ```

### 3. Clone
- **函数名（Function Name）**：Clone
- **描述（Short Description）**：克隆栈中指定对象，生成与原对象完全一致的副本并压入栈顶。
- **参数（Parameters）**：
  - 无参数（函数通过栈上下文定位目标对象）
- **返回值（Returns）**：
  - 类型：与原对象一致（默认`BYTES`）
  - 含义：原对象的克隆副本，压入栈顶
- **使用示例（Example）**：
  ```python
    a = Push(10)
    result = a.Clone()  # 克隆变量a
  ```

### 4. Slice

`data.Slice(start, length)` 消费字节串并返回截取的字节串。需要再次使用原值时，先用 `Clone()` 保存副本。

- `start` 为从 0 开始的字节偏移量，`-1` 也表示从头开始。
- `length` 为截取的字节数，`-1` 表示取到末尾。编译器拒绝同时选择起点和终点的特殊组合，即 `Slice(0, -1)` 和 `Slice(-1, -1)`。

```python
Contract CheckSlices:
    def main():
        data = Push(0x01020304)
        first = data.Clone()
        result1 = first.Slice(-1, 2)
        second = data.Clone()
        result2 = second.Slice(1, -1)
        result3 = data.Slice(1, 2)
        EqualVerify(result1, 0x0102)
        EqualVerify(result2, 0x020304)
        Return(Equal(result3, 0x0203))
```

### 5. Delete
- **函数名（Function Name）**：Delete
- **描述（Short Description）**：删除一个或多个变量，支持结构体变量的递归删除（自动删除其所有字段）。
- **参数（Parameters）**：
  - `variable1, variable2, ...`
    - 类型（Type）：任意类型
    - 是否可选（Optional/Required）：Required（至少1个）
    - 用途：需要删除的变量，支持普通变量和结构体变量
    - 默认值：无
- **返回值（Returns）**：
  - 类型：无返回值
  - 含义：仅执行变量删除操作，无具体返回内容
- **使用示例（Example）**：
  ```python
    # 删除单个普通变量
    Delete(x)  # 删除主栈或副栈中的变量x

    # 删除结构体变量（递归删除字段）
    # 存在结构体person，包含person.name（字符串）、person.age（整数）
    Delete(person)  # 同时删除person、person.name、person.age

    # 批量删除多变量
    Delete(a, b, c)  # 批量删除变量a、b、c
  ```

### 6. Pop
- **函数名（Function Name）**：Pop
- **描述（Short Description）**：在编译器层面从主栈或副栈移除指定变量（仅更新编译期栈状态与符号表，不生成任何字节码）。若目标是结构体变量，则会同时移除其所有字段（以 `var.` 为前缀的符号）。
- **参数（Parameters）**：
  - `variable`
    - 类型（Type）：任意类型
    - 是否可选（Optional/Required）：Required
    - 用途：需要被移除的目标变量（若为结构体变量，则连同其字段一并移除）
    - 默认值：无
- **返回值（Returns）**：
  - 类型：无返回值
  - 含义：仅执行编译期的“移除/清栈”效果，不返回具体值，也不产生操作码
- **使用示例（Example）**：
  ```python
    # 移除普通变量（从主栈或副栈查找并移除）
    a = Push(10)
    Pop(a)

    # 移除结构体变量（会递归移除字段符号，例如 person.name / person.age）
    # 前提：person 是一个结构体变量，存在 person.name、person.age 等字段
    Pop(person)
  ```

### 7. Push
- **函数名（Function Name）**：Push
- **描述（Short Description）**：将指定值（字面量或变量）从固定区（fixed area）推送至主栈，仅支持固定区数据。
- **参数（Parameters）**：
  - `value`
    - 类型（Type）：任意类型（字面量或固定区变量）
    - 是否可选（Optional/Required）：Required
    - 用途：需要从固定区推送至主栈的数据
    - 默认值：无
- **返回值（Returns）**：
  - 类型：BYTES
  - 含义：推送到主栈的数据（与输入数据类型一致，默认视为`BYTES`）
- **使用示例（Example）**：
  ```python
    # 推送字面量
    first = Push(10)  # 推送10到主栈

    # 推送固定区变量
    msg: string = "hello"
    second = Push(msg)  # 推送msg的值到主栈
  ```

### 8. Keep
- **函数名（Function Name）**：Keep
- **描述（Short Description）**：零成本抽象函数，用于标记需要保留的变量。
- **参数（Parameters）**：
  - `variable1, variable2, ...`
    - 类型（Type）：任意类型（默认视为`BYTES`）
    - 是否可选（Optional/Required）：Required（至少1个）
    - 用途：需要标记保留的变量
    - 默认值：无
- **返回值（Returns）** 在字节码生成阶段只标记保留的变量，不会为结果分配新栈槽。请将 `Keep` 用作独立语句。`ast` 对单个变量做标记后会返回它的值。
- **使用示例（Example）**：
  ```python
    # 保留单个变量
    a = Push(10)
    Keep(a)  # 标记保留变量a

    # 保留多个变量
    x = Push(123)
    y = Push("hello")
    Keep(x, y)  # 标记保留变量x、y
  ```
