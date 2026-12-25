# AtomicProof Interpreter 编译诊断指南

`compile` 遇到错误时会返回非零退出状态。优先查看标准错误中的第一条诊断，修正后再检查后续错误和产物。
`ast` 使用独立的运行时错误报告，`run` 还会输出虚拟机状态。排查运行失败时，可先用 `compile` 确认字节码生成是否成功。

## 一、阅读诊断

位置完整时，诊断采用 GCC 风格的格式。无法定位源文件、行或列时，相应部分可以省略。

```text
filename:line:column: severity: message
```

| 严重程度 | 行为 |
|---|---|
| `note` | 补充信息，不累计错误或警告 |
| `warning` | 累计警告，允许继续编译 |
| `error` | 累计错误，当前阶段或后续阶段可停止 |
| `fatal error` | 输出诊断并退出进程 |

诊断可包含源码、指向错误位置的 `^` 及修复建议。第五节的最小用例会产生以下输出，示例省略了终端颜色和空行。

```text
duplicate.ct:3:9: error: Variable 'data' redeclared
            data: hex = 0x01
            ^

=== Compilation Summary ===
Errors: 1
Warnings: 0
Compilation failed.
```

## 二、诊断的收集与输出

诊断数据定义在 [error_types.h](../src/error/error_types.h)。以下省略了构造函数。

```cpp
// 错误类型定义
enum class ErrorSeverity { NOTE, WARNING, ERROR, FATAL };
enum class ErrorCategory { LEXICAL, SYNTAX, SEMANTIC, TYPE, LINKER, IO, INTERNAL };

// 错误信息结构
struct ErrorInfo {
    ErrorSeverity severity;
    ErrorCategory category;
    std::string code;
    std::string message;
    SourceLocation location;
    std::string suggestion;
    std::vector<std::string> context;
};
```

[ErrorManager](../src/error/error_manager.cpp) 是进程内共享的单例。`reportError()` 记录诊断、更新计数并立即写入标准错误。
`printAllErrors()` 仅输出统计摘要。`hasErrors()`、`getErrorCount()`、`getWarningCount()` 可用于判断编译结果。

[LexerPass](../src/lexer_pass.h) 在展开导入时为每个源文件调用 `setSourceContent()`，并通过 `setSourceMap()` 登记展开后的行号映射。
[ParserPass](../src/parser_pass.h) 将 AST 位置映射回原始文件。检查导入库错误时，优先打开诊断指向的库文件。
对已有文件名的位置，`ErrorManager` 不会再次映射行号。

默认上限为 20 条错误。达到上限或报告致命错误时，`reportError()` 调用 `exit(1)`。在库调用场景中，外层捕获 C++ 异常无法拦截这一退出路径。

## 三、报告错误

以下片段使用 [error_manager.h](../src/error/error_manager.h) 中的宏，假定调用方已取得文件名、行、列及相关标识符。

```cpp
// 词法错误
LEXICAL_ERROR("invalid identifier '" + text + "'",
              SourceLocation(filename, line, column),
              "Identifiers must start with a letter or underscore");

// 语法错误
SYNTAX_ERROR("expected ':' after function parameters",
             SourceLocation(filename, line, column),
             "Add ':' before the indented function body");

// 语义错误
SEMANTIC_ERROR("redefinition of '" + name + "'",
               SourceLocation(filename, line, column),
               "Use a different name or remove duplicate declaration");
```

## 四、隔离多次编译的诊断

[CompilerDriver::compileSource](../src/compiler/compiler_driver.cpp) 会先清除上一次的状态。直接使用错误管理器时，可在开始独立编译前依次执行以下操作。

```cpp
auto& manager = ErrorManager::getInstance();
manager.clear();
manager.setSourceContent(filename, source);
manager.setColorOutput(false);
manager.setShowContext(true);
manager.setMaxErrors(20);
```

`clear()` 清除错误、计数、源码和行号映射，保留颜色、上下文和上限设置。以上操作适用于顺序执行的调用，单例没有为并发编译提供独立的诊断列表。

`-l none` 控制 [Logger](../src/log/logger.h)，不会屏蔽错误管理器的输出。脚本应同时检查退出状态、诊断片段及产物，避免把上次成功编译留下的 JSON 当作新结果。

## 五、测试和验证

### 1. 测试用例设计

每个失败用例单独编译，避免前一个语法错误影响后续检查。可分别覆盖以下情况。

| 阶段 | 输入 | 预期诊断片段 |
|---|---|---|
| 词法 | 字符串缺少闭合引号 | `unterminated string literal` |
| 语法 | 函数参数列表后缺少冒号 | `Expected ':'` |
| 语义 | 局部变量与参数同名 | `Variable 'data' redeclared` |

### 2. 最小失败用例

从仓库根目录用 Bash 执行，要求已构建 `build/bin/utxo_Interpreter`。临时目录用于隔离日志和输出文件。用例同时检查退出状态、诊断内容和失败时的产物。

```bash
(
    set -eu
    interpreter="$PWD/build/bin/utxo_Interpreter"
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    cd "$work"
    cat >duplicate.ct <<'CT'
Contract Duplicate:
    def main(data: hex):
        data: hex = 0x01
        Return(Hash160(data))
CT
    if "$interpreter" -l none compile duplicate.ct 2>diagnostics.log; then
        echo "重复声明应当编译失败" >&2
        exit 1
    fi
    cat diagnostics.log
    grep -Fq "Variable 'data' redeclared" diagnostics.log
    test ! -e duplicate.json
)
```

### 3. 回归测试

下面两项回归覆盖编译成功、编译失败及所有权诊断。脚本运行时会切换工作目录，指定其他解释器时请给出绝对路径。

```bash
APC_COMPILER="$PWD/build/bin/utxo_Interpreter" bash test/compiler_regression/run_compiler_regression.sh
APC_COMPILER="$PWD/build/bin/utxo_Interpreter" bash test/compiler_regression/run_ownership_regression.sh
```

[全局常量回归](../test/global_constants/README.md)还会检查错误行号，例如构造函数参数与全局常量重名时，报告的位置应指向源码中的参数。
