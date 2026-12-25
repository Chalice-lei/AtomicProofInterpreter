# 标准库中的 Schnorr 验证示例

[stdlib/std/schnorr.ct](../stdlib/std/schnorr.ct) 定义 `Library std.schnorr`。本页说明如何编译调用示例，以及如何检查它生成的脚本模板。这里的实现使用模乘运算，参数格式与 BIP-340 不兼容。

## 1. 编译示例

在仓库根目录执行以下命令。示例写入临时目录，不依赖本地未跟踪的合约文件。两段循环展开后指令较多，建议使用 Release 构建。

```bash
root="$PWD"
out=$(mktemp -d)
(
    set -eu
    cd "$out"
    cat >schnorr_demo.ct <<'CT'
import std.schnorr

Contract SchnorrDemo:
    def main(msg: hex, R: hex, s: hex):
        schnorrVerify(msg, R, s, self.pubKey, self.generator, self.modulus)
CT
    APC_STDLIB_PATH="$root/stdlib" "$root/build/bin/utxo_Interpreter" -l none compile schnorr_demo.ct 2>diagnostics.log
    test -s schnorr_demo.json
    printf '%s\n' "$out/schnorr_demo.json"
)
```

诊断写入 `$out/diagnostics.log`。若无法找到库，参见[标准库查找顺序](LIBRARY_TEMPLATE_SYSTEM.md)。

## 2. 调用与参数

| 参数 | 示例来源 | 库内处理 |
|---|---|---|
| `msg` | `main` 参数 | 消息原始字节，直接参与哈希，不做整数转换 |
| `R` | `main` 参数 | 保留原始字节参与哈希，另取其小端无符号整数值参与模运算 |
| `s` | `main` 参数 | 小端无符号指数，循环处理低 256 位 |
| `pubKey`、`generator`、`modulus` | `self.*` 占位符 | 分别按小端无符号整数读取公钥 y、生成元 g 和模数 p |

示例没有定义 `__init__`。脚本模板中的三个 `self.*` 占位符需要在执行前绑定。修改 `R` 的前导或尾随字节会改变哈希输入，即使数值相同，也不能在计算哈希之前擅自规范化它。

## 3. 验证等式与代码结构

库先计算挑战值，再比较等式两边。下式的 `||` 表示字节拼接。

```text
e   = unsignedLE(SHA-256(R || msg))
lhs = g^s mod p
rhs = (unsignedLE(R) × y^e) mod p
NumEqualVerify(lhs, rhs)
```

- **无符号转换**。ScriptNum 使用小端符号绝对值表示。库在原始字节尾部追加 `0x00`，再调用 `BinToNum`，让最高有效字节的高位作为数值位处理。
- **平方乘法**。每轮用 `Mod(e.Clone(), 2)` 取得最低位，再用 `Div(e, 2)` 更新指数。乘数 `bit × base + (1 - bit)` 在位为 0 时取 1，位为 1 时取当前底数。累乘结果与底数平方都对模数取余。
- **展开与所有权**。库在一个函数内直接写出 `gs_*`、`ye_*` 两段循环。中间值还要重复使用时显式 `Clone()`，循环后用 `Pop` 清理临时值。
- **位宽**。两段循环各展开 `Range(0, 256)`。SHA-256 摘要正好有 256 位。调用方需确保指数 `s` 适合该位宽，代码中没有单独的超长拒绝步骤。缩减迭代次数会丢弃高位并改变验证结果。

## 4. 检查脚本模板

以下是本仓库 Release 构建、默认 `legacy_v1` 格式下编译上述示例的实测结果。计数随代码生成和优化规则而变化。

| 项目 | 观测值 |
|---|---:|
| 每段循环的迭代次数 | 256 |
| 未绑定的占位符 | 3 |
| 从 `lock.hex` 排除占位符后的已知字节数 | 16,936 |
| `lock.asm` 按空白分隔的项数 | 16,933 |
| 编译警告数 | 1,032 |

源码中的部分注释仍写着 32 次。实际两个循环都使用 `Range(0, 256)`。完整脚本长度还应计入绑定参数及其压栈编码。在同一终端运行以下命令可复核计数。

```bash
python3 - "$out/schnorr_demo.json" <<'PY'
import json, re, sys
with open(sys.argv[1], encoding="utf-8") as f:
    lock = json.load(f)["lock"]
known, placeholders = re.subn(r"<[^>]+>", "", lock["hex"])
print("已知字节", len(bytes.fromhex(known)), "占位符", placeholders)
print("ASM 项", len(lock["asm"].split()))
PY
```

## 5. 验证范围

警告包括变量重绑定以及作用域清理时找不到栈槽等问题。生成 JSON 仅说明编译完成，不能据此认定脚本执行正确。

- 模板中三个 `self.*` 占位符仍需绑定。[调试器核心](../src/debugger/core/debugger_core.cpp) 解码前检查脚本是否为完整十六进制。
- 库按小端脚本数设计，而本地模拟器中的 `OP_BIN2NUM` 按大端序累加，详见[数字转换函数](../doc/BUILTIN_FUNCTION_DOC.md)。
- 本仓库的 [StackElement::toInt](../src/debugger/vm/stack_state.cpp) 使用 `int64_t`，对超过 8 字节的输入返回空值。[BVM 模拟器](../src/debugger/vm/bvm_simulator.cpp)的数值运算受此限制。
- 本页只复核了示例编译和脚本规模，尚未以完整参数和签名向量验证执行结果，也未验证节点接受情况。
