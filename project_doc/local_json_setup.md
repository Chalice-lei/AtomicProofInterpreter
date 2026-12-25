# 使用本地 nlohmann/json 构建 AtomicProof Interpreter

以下命令在项目根目录执行，要求 CMake 3.28 或以上及 C++20 编译器。默认启用调试器，CMake 会查找线程库。Readline 可选。

## 选择 JSON 来源

[CMakeLists.txt](../CMakeLists.txt) 按下列优先级选择依赖。

| 配置 | 行为 |
|---|---|
| `-DJSON_LOCAL_PATH=/path/to/json` | 使用指定目录，路径错误时配置失败。优先级最高 |
| `-DUSE_SYSTEM_JSON=ON` | 查找系统 nlohmann_json 3.10.0 或以上，找不到时回退到自动下载 |
| 默认 | 通过 Git 获取 nlohmann/json v3.11.3，`-DUSE_GITEE_MIRROR=ON` 可切换该库的下载源 |

本地路径需要指向以下目录结构中的根目录，例如 `$HOME/local_deps/json`。

```text
json/
└── include/
    └── nlohmann/
        ├── json.hpp
        └── ...                 # 完整源码所需的其他头文件
```

或只准备发行版的单头文件。

```text
json/
└── single_include/
    └── nlohmann/
        └── json.hpp
```

两种结构同时存在时优先使用 `include/`。CMake 也能识别根目录直接放置的 `json.hpp`，但项目源码使用 `#include <nlohmann/json.hpp>`，仅有裸文件的目录无法提供该路径。请按上面的单头文件结构存放。

## 在联网机器上准备源码

已有依赖可跳过下载。下面使用项目默认版本，离线机器需能读取这些目录及其子目录。

```bash
mkdir -p "$HOME/local_deps"
git clone --depth 1 --branch v3.11.3 https://github.com/nlohmann/json.git "$HOME/local_deps/json"
```

如果只需要 JSON 单头文件，可以用以下命令替代上面的 JSON 仓库下载。

```bash
mkdir -p "$HOME/local_deps/json/single_include/nlohmann"
curl -fL https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp \
    -o "$HOME/local_deps/json/single_include/nlohmann/json.hpp"
```

## 离线构建与验证

将 JSON 源码目录或整理好的单头文件目录复制到构建机。下面的命令同时启用调试器和测试。默认的 `BUILD_TESTING` 为 `OFF`。

```bash
cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Debug \
    -DJSON_LOCAL_PATH="$HOME/local_deps/json" \
    -DBUILD_DEBUGGER=ON -DBUILD_TESTING=ON
cmake --build build --parallel 4
./build/bin/utxo_Interpreter --version
ctest --test-dir build --output-on-failure
```

只需要编译和 AST 解释时，可以用独立的目录关闭调试器。`run`、`debug` 和 `debug-server` 依赖调试器中的虚拟机。

```bash
cmake -S . -B build-no-debugger \
    -DJSON_LOCAL_PATH="$HOME/local_deps/json" \
    -DBUILD_DEBUGGER=OFF
cmake --build build-no-debugger --parallel 4
./build-no-debugger/bin/utxo_Interpreter ast test/global_constants/runtime.ct main
```

最后一条命令应返回整数 `9`。

## 排查路径问题

- 配置输出中应能看到本地路径和检测到的目录结构。可在 `build/CMakeCache.txt` 中核对 `JSON_LOCAL_PATH`。
- 如果仍然出现下载提示，请检查路径是否为空或系统包查找是否失败。离线构建推荐显式传入已验证的本地路径。
- 若切换到系统 JSON，重新配置时传入 `-DJSON_LOCAL_PATH= -DUSE_SYSTEM_JSON=ON` 清空原缓存路径，或使用新构建目录。
- 若编译器找不到 `nlohmann/json.hpp`，请确认传给 CMake 的路径指向根目录，且多头文件版本包含所有依赖头文件。
