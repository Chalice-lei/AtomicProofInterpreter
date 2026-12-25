# AtomicProof Interpreter 发布指南

在 Linux 项目根目录运行[发布脚本](../scripts/release-packager.sh)。它读取 `build/bin/utxo_Interpreter`，将本机程序打包到 `dist/`。生成 Windows 可执行文件请使用[跨平台构建和打包指南](CROSS-PLATFORM-UNIFIED.md)。

## 配置版本和构建

[CMakeLists.txt](../CMakeLists.txt) 用 `PROJECT_VERSION_MAJOR`、`PROJECT_VERSION_MINOR`、`PROJECT_VERSION_PATCH` 和 `PROJECT_VERSION_SUFFIX` 组成版本号。后缀为空时生成正式版本，如 `1.0.0`。设置为 `rc1` 时生成 `1.0.0-rc1`。

脚本从已构建程序的 `--version` 读取版本号。切换提交或修改版本后，重新配置并核对程序输出中的版本、构建模式和 Git 提交。依赖要求见[本地 JSON 配置](local_json_setup.md)。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DBUILD_DEBUGGER=ON
cmake --build build --parallel 4
./build/bin/utxo_Interpreter --version
git rev-parse HEAD
ctest --test-dir build --output-on-failure
```

若测试失败，按[测试说明](../test/README.md)单独复跑对应套件。`compiler-sync-regression` 会为生命周期清理用例开启 INFO 日志，同时检查控制台和临时目录中的日志文件。Release 默认关闭控制台日志，手工复核时可执行 `./build/bin/utxo_Interpreter -l info compile <file.ct>`，在 `log/` 中查看优化记录。

## 选择打包格式

CMake 项目名和包名前缀为 `utxo_interpreter`，可执行文件名为 `utxo_Interpreter`。以版本 `1.0.0` 为例，下面列出[快速发布菜单](../scripts/quick-release.sh)对应的直接命令。

| 菜单 | 命令 | 结果 |
|---|---|---|
| 1 | `./scripts/release-packager.sh tar.gz` | 默认格式，生成 `dist/utxo_interpreter-v1.0.0.tar.gz` |
| 2 | `./scripts/release-packager.sh zip` | 生成 `dist/utxo_interpreter-v1.0.0.zip`，内含同一个 Linux 程序。缺少 `zip` 时脚本会跳过，应检查文件是否生成 |
| 5 | `./scripts/release-packager.sh --minimal tar.gz` | 省略 `install.sh`，保留文档、标准库和版本信息 |

默认会复制本地 `doc/` 目录和存在时的 `README.md`。可用 `--no-docs` 排除文档。需要精简包时可同时指定 `--minimal --no-docs`。脚本只在本地创建文件。

打包脚本使用 `zip -r` 更新已有 ZIP，旧条目可能保留。切换文档或安装脚本选项时，先移走同名 ZIP，再检查新包的目录。

**注意** 选项 `--clean` 会先删除整个 `dist/`，包括历史版本和跨平台包。即使后续打包失败，原文件也已删除。

### 当前脚本的限制

- 菜单 3 调用 `deb`。脚本将含下划线的项目名 `utxo_interpreter` 写入 `Package` 字段，`dpkg-deb` 会拒绝该包名。脚本中写入的目标架构固定为 `amd64`。
- 帮助中列出的 `rpm` 和 `appimage` 分别调用未定义的 `create_rpm_package` 和 `create_appimage_package`。
- 菜单 4 和 6 调用 `all`，会依次尝试上述格式，可能只生成部分文件。菜单 6 还启用 `--clean`。需要可复查的发布包时请单独选择 tar.gz 或 ZIP。

## 检查压缩包

标准包的目录结构如下。

```text
utxo_interpreter-v1.0.0/
├── bin/utxo_Interpreter
├── share/apc/stdlib/std/
│   ├── p2pkh.ct
│   └── schnorr.ct
├── doc/
├── install.sh
└── VERSION
```

将包解压到空目录，核对版本，并在没有项目配置的工作目录编译一个使用标准库的合约。这样可以检查程序能否找到随包分发的模板。

```bash
(
    set -eu
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    tar -xzf dist/utxo_interpreter-v1.0.0.tar.gz -C "$work"
    # 检查 ZIP 时，改用 unzip dist/utxo_interpreter-v1.0.0.zip -d "$work"
    cd "$work/utxo_interpreter-v1.0.0"
    ./bin/utxo_Interpreter --version
    test -s share/apc/stdlib/std/p2pkh.ct
    test -s share/apc/stdlib/std/schnorr.ct
    cat >wallet.ct <<'CT'
import std.p2pkh

Contract MyWallet:
    def main(signature: hex, pubKey: hex):
        ok = verifyP2PKH(signature, pubKey, self.pubKeyHash)
        return ok
CT
    env -u APC_STDLIB_PATH ./bin/utxo_Interpreter compile wallet.ct
    test -s wallet.json
    grep -Fq 'OP_CHECKSIG' wallet.json
)
```

解压后可以直接使用。可选的 `./install.sh` 会把程序复制到当前用户的 `~/.local/bin`，以 root 身份运行时安装到 `/usr/local/bin`。安装脚本会替换同一前缀下已有的 `share/apc/stdlib/`，如有自定义模板请先备份。
