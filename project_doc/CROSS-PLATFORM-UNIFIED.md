# 在 Linux 上构建和打包 Linux 与 Windows 版本

[构建脚本](../scripts/cross-platform-builder.sh)按平台生成 `builds/<平台>/bin/`，[打包脚本](../scripts/cross-platform-packager.sh)读取这些目录并把包写到 `dist/`。单独使用 `build/bin/` 下的 Linux 可执行文件时，请参见[发布指南](RELEASE-GUIDE.md)。

以下命令均在项目根目录执行。

## 准备工具链

需要 Bash、Make、CMake 3.28 或以上和支持 C++20 的编译器。默认启用调试器并查找线程库。首次配置默认下载 nlohmann/json v3.11.3，离线配置见下文。

Windows 交叉编译要求目标平台的 MinGW-w64 C、C++ 编译器和 `windres`。在 Debian 或 Ubuntu 上可以按目标安装相应工具，并确认本机 CMake 版本。

```bash
sudo apt install build-essential cmake git zip unzip
sudo apt install gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64
sudo apt install gcc-mingw-w64-i686 g++-mingw-w64-i686
cmake --version
./scripts/cross-platform-builder.sh --check-deps
command -v x86_64-w64-mingw32-g++ x86_64-w64-mingw32-windres
command -v i686-w64-mingw32-g++ i686-w64-mingw32-windres
```

`--check-deps` 检查 CMake 和 Make，缺少交叉 GCC 时只发出警告。还需按实际目标检查 G++、资源编译器和依赖头文件。构建脚本直接调用 `make`，请使用兼容的 CMake 生成器。

## 选择目标

| 目标 | 编译参数 | 生成的可执行文件 |
|---|---|---|
| Linux 本机 | `linux`，默认 | `builds/linux/bin/utxo_Interpreter` |
| Windows 64 位 | `windows-64` | `builds/windows-64/bin/utxo_Interpreter.exe` |
| Windows 32 位 | `windows-32` | `builds/windows-32/bin/utxo_Interpreter.exe` |

只需要 Windows 64 位时可单独构建并打包该平台。

```bash
./scripts/cross-platform-builder.sh --release --jobs 4 windows-64
./scripts/cross-platform-packager.sh single --platform windows-64
```

构建三个平台并生成各自的包和合集包时，使用 `all`。

```bash
./scripts/cross-platform-builder.sh --release --jobs 4 all
./scripts/cross-platform-packager.sh all
```

- 构建脚本接受一个平台或 `all`。`--release` 显式选择 Release，`--jobs N` 控制并行数，`--clean` 删除所选平台的构建目录及其配置缓存。
- 打包脚本支持 `single --platform <平台>`、`multi` 和 `all`。默认的 `all` 收集已有平台的产物，即使某个平台没有构建，也可能生成其他平台的包。只需合集时使用 `multi`。
- `--no-docs` 省略文档，`--minimal` 省略单平台包的安装脚本。重新生成同名 ZIP 前请移走旧包，避免 `zip -r` 保留旧条目。**跨平台打包脚本的 `--clean` 会在打包前删除整个 `dist/`，包括普通 Linux 发布包。**
- 打包脚本优先从 Linux 程序读取版本。仅有 Windows 产物时会尝试从可执行文件字符串、Wine 或 CMake 版本配置获取版本。请核对参与打包的各平台构建对应同一提交及版本。

## 离线配置和详细日志

准备好[本地依赖](local_json_setup.md)后，可直接使用 CMake 指定依赖路径。下面演示 Windows 64 位构建。32 位时将目录名改成 `windows-32`，并将工具链前缀改成 `i686-w64-mingw32`。

```bash
cmake -S . -B builds/windows-64 \
    -DCMAKE_BUILD_TYPE=Release \
    -DCROSS_COMPILE_TARGET=x86_64-w64-mingw32 \
    -DJSON_LOCAL_PATH="$HOME/local_deps/json"
cmake --build builds/windows-64 --parallel 4 --verbose
./scripts/cross-platform-packager.sh single --platform windows-64
```

## 核对产物

以下示例假设三个平台都已成功构建，版本为 `1.0.0`，且系统有 `zip`。程序名为 `utxo_Interpreter`，有 Linux 构建时包名前缀取自 CMake 项目名 `utxo_interpreter`。只有 Windows 产物时，部分版本回退路径会用程序名作前缀。缺少 `zip` 时 Windows 单平台包也会使用 tar.gz。

```text
dist/
├── utxo_interpreter-v1.0.0-linux.tar.gz
├── utxo_interpreter-v1.0.0-windows-64.zip
├── utxo_interpreter-v1.0.0-windows-32.zip
└── utxo_interpreter-v1.0.0-multiplatform.tar.gz
```

| 包 | 包内路径（相对于解压后的包根目录） |
|---|---|
| Linux | `bin/utxo_Interpreter`、`share/apc/stdlib/`、`install.sh` |
| Windows | `utxo_Interpreter.exe`、`stdlib/`、`install.bat`，以及找到的 DLL 和依赖说明 |
| 多平台合集 | 按已有平台创建 `linux/`、`windows-64/`、`windows-32/` 子目录，各自保留程序及标准库布局，根目录含 `README-MultiPlatform.txt` |

各包根目录下都有 `VERSION`，默认还会复制 `doc/`。单平台程序可直接从解压目录运行，安装脚本可选。

```bash
./builds/linux/bin/utxo_Interpreter --version
tar -tzf dist/utxo_interpreter-v1.0.0-linux.tar.gz
unzip -l dist/utxo_interpreter-v1.0.0-windows-64.zip
unzip -l dist/utxo_interpreter-v1.0.0-windows-32.zip
tar -tzf dist/utxo_interpreter-v1.0.0-multiplatform.tar.gz
```

### Windows 运行库

打包脚本按固定的 MinGW GCC `13-win32` 路径查找 `libstdc++-6.dll` 和 `libgcc_s_seh-1.dll`（两个目标均查找此名称），另查找 `libwinpthread-1.dll`。缺失文件会产生警告，脚本仍可生成包。实际编译器版本或线程模型不同时，要核对 DLL 来源及位数，尤其要检查 32 位程序是否依赖 `libgcc_s_dw2-1.dll`。

```bash
x86_64-w64-mingw32-g++ --version
x86_64-w64-mingw32-g++ -print-file-name=libstdc++-6.dll
x86_64-w64-mingw32-objdump -p builds/windows-64/bin/utxo_Interpreter.exe | grep 'DLL Name'
i686-w64-mingw32-g++ -print-file-name=libgcc_s_dw2-1.dll
i686-w64-mingw32-objdump -p builds/windows-32/bin/utxo_Interpreter.exe | grep 'DLL Name'
```

使用 MinGW GCC 13-win32 构建时，实测 32 位程序依赖 `libgcc_s_dw2-1.dll`，脚本生成的包内缺少该文件。若上面的依赖列表中有它，请先将同一工具链查到的 DLL 放到解压目录中，与 EXE 同级，并在分发前重新打包核对。若查询只返回文件名，说明编译器没有找到该 DLL。

在匹配的 Windows 环境下解压，进入包目录运行以下 PowerShell 命令，检查标准库是否随程序分发。

```powershell
.\utxo_Interpreter.exe --version
Get-ChildItem .\stdlib\std\*.ct
```

如已配置 Wine，可在 Linux 上从解压目录执行 `wine ./utxo_Interpreter.exe --version` 作初步检查。

## Docker 和持续集成

[Docker 脚本](../scripts/docker-build.sh)使用 [docker/Dockerfile](../docker/Dockerfile) 构建镜像，将本地 `builds/` 和 `dist/` 挂载到容器。使用前请核对镜像中的 CMake 版本和两套 MinGW G++ 工具链，当前 Dockerfile 的安装列表只显式列出交叉 GCC，镜像中的工具也要满足 CMake 3.28 和 C++20 要求。首次下载依赖需要网络或预先准备的本地依赖。

仓库现有的 [GitHub Actions 工作流](../.github/workflows/feishu-notify.yml)处理 `main`、`test` 分支的推送与拉取请求，按变更内容触发构建和通知。推送版本标签不会自动创建 Release 或上传这些包。
