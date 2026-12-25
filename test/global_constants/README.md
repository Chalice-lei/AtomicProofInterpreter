# 合约级全局常量回归

在 `Contract` 开头使用 `global Name = <标量字面量>`，声明位置早于 `Struct` 和 `def`。例如 [basic.ct](basic.ct) 声明了两个常量。

```ct
global TapeFlag = "TBC20TAPE"
global TapeFlagSize = 9
```

[回归脚本](run_global_constant_regression.sh)将本目录的合约复制到临时目录，分别检查以下行为。

- 对比基本用法、私有函数、导入库和未使用常量与相应基线的 `lock`，检查 ABI 和构造参数中没有额外的常量参数。
- 编译 number、string、hex、address 字面量，以及在表达式、分支和构造函数中读取常量的例子。库函数可以读取宿主合约的常量。
- 拒绝重复声明、赋值、遮蔽、声明位置错误、非字面量初始化、非法未用字面量和库内声明。失败用例应返回非零状态、包含预期诊断且不生成新 JSON。
- 用 [runtime.ct](runtime.ct) 检查 `ast`、`run` 和 `shell` 返回整数 `9`，并在 `compiler-repl` 中输入等价合约。缺少 VM 支持时脚本检查相应诊断。

在仓库根目录运行，需要 Bash、Python 3 和已构建的解释器。

```bash
bash test/global_constants/run_global_constant_regression.sh
```

可以通过第一个位置参数指定解释器，通过环境变量选择标准库。

```bash
APC_STDLIB_PATH="$PWD/stdlib" \
    bash test/global_constants/run_global_constant_regression.sh build/bin/utxo_Interpreter
```

启用 `BUILD_TESTING` 时也可以执行 `ctest --test-dir build -R '^global-constant-regression$' --output-on-failure`。
