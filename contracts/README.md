# 合约示例

这里保留了原 `test/` 下的教程和手工示例，分组和文件名不变。自动化测试及其输入文件见 [test/](../test/README.md)。

- [入门教程](beginner's_tutorial_on_compiler/) 包含中英文示例，涵盖循环、成员变量和函数。
- [完整合约](contract_file/) 包含计数器、订单簿和价格预言机等示例。
- `test_*/` 按语法、类型、函数、循环和内建操作分组，方便单独尝试语言特性。

构建解释器后，在仓库根目录执行以下命令。编译产物写入 `build/`，教程目录名中的单引号用双引号包住。

```bash
(
    cd build
    ./bin/utxo_Interpreter compile "../contracts/beginner's_tutorial_on_compiler/p2pkh.ct"
    ./bin/utxo_Interpreter --asa compile ../contracts/contract_file/counter.ct
)
```

`counter.ct` 在子作用域内操作副栈，编译该示例时需要 `--asa`。相关检查见[栈管理机制](../project_doc/STACK_MANAGEMENT_MECHANISM.md)。
