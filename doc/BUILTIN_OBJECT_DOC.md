# 内置对象文档

`self` 提供合约成员占位符，`BVM` 提供执行时的交易数据。合约源码中使用小写的 `self` 和大写的 `BVM`。

## 1. self 对象

`self.pubKey` 表示部署时绑定的公钥。出现在 `OP_RETURN` 之前的占位符需要固定字节长度。下面的构造函数用 `hex33` 声明 33 字节的公钥，编译结果中的占位符为 `<self.pubKey33>`。

```python
Contract TrustedKey:
    def __init__(key: hex33):
        self.pubKey = key

    def main(signature: hex):
        Return(CheckSig(signature, self.pubKey))
```

`CheckSig` 依次接收签名和公钥。若合约只保存公钥哈希，解锁方还需提供公钥，参见[标准 P2PKH 库](../stdlib/std/p2pkh.ct)的三参数调用。

将示例保存为 `TrustedKey.ct` 后，可在 AST 模式下用 `--self` 提供成员值，使用 `--bvm` 指定[模拟验签结果](BUILTIN_FUNCTION_DOC.md)。下列命令只测试合约逻辑。

```bash
./build/bin/utxo_Interpreter ast TrustedKey.ct main 0x1122 \
  --self pubKey=0x03000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f \
  --bvm checkSigResult=true
```

## 2. BVM 对象

编译器将下列成员访问转换为选择值和 `OP_PUSH_META`。表中列出常规交易数据布局。直接注入的字节串可以有不同长度。

| 成员名 | 选择值 | 内容 |
|---|---:|---|
| `BVM.version` | 1 | 交易版本，4 字节小端 |
| `BVM.locktime` | 2 | 锁定时间，4 字节小端 |
| `BVM.inputCount` | 3 | 输入数量，4 字节小端 |
| `BVM.outputCount` | 4 | 输出数量，4 字节小端 |
| `BVM.inputsHash` | 5 | 输入摘要，32 字节 |
| `BVM.unlockingInput` | 6 | 当前输入引用的前序交易 ID（32 字节）、输出索引（4 字节）和当前输入的序列号（4 字节） |
| `BVM.outputsHash` | 7 | 输出摘要，32 字节 |

使用 `ast` 时，可通过 `--bvm 字段名=值` 或 `--txfile` 提供数据。访问缺失字段会报错。`run` 通过 `--txfile` 载入上下文，交互式调试器使用 `settxfile` 和 `showtx`。未提供交易数据时，字节码模拟器使用默认值，版本、输入数量和输出数量均为 1，锁定时间为 0，后三项为对应长度的全零字节串。

下面从当前输入中取出前 32 字节，与参数逐字节比较。

```python
Contract ParentInput:
    def main(expectedTxid: hex32):
        txid = BVM.unlockingInput.Slice(0, 32)
        Return(Equal(txid, expectedTxid))
```

将示例保存为 `ParentInput.ct`，在仓库根目录用[示例交易上下文](../test/interpreter/bytecode_unlocking_input_context.json)执行。把命令中的 `run` 改成 `ast` 可在 AST 模式下核对结果，两种模式均返回真。

```bash
./build/bin/utxo_Interpreter run ParentInput.ct main \
  0x000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f \
  --txfile test/interpreter/bytecode_unlocking_input_context.json
```
