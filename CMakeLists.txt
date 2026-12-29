# =============================================================================
# AtomicProof Interpreter - CMake Configuration
# =============================================================================
# 项目描述: AtomicProof Interpreter (链接上游 AtomicProofCompiler 核心库)
# 版本: 1.0.0
# 语言: C++20
# 最低CMake版本: 3.28
#
# 🚀 构建选项说明:
#   -DAPC_SOURCE_DIR=/path/to/AtomicProofCompiler  指定上游编译器源码路径（默认 ../AtomicProofCompiler）
#   -DUSE_SYSTEM_JSON=ON                           使用系统安装的 nlohmann/json
#   -DUSE_GITEE_MIRROR=ON                          使用 Gitee 镜像
#   -DJSON_LOCAL_PATH=/path/to/json                指定本地 nlohmann/json 库路径
#   -DCMAKE_BUILD_TYPE=Debug|Release               设置构建类型（默认 Release）
#   -DBUILD_DEBUGGER=ON|OFF                        启用或关闭调试器/BVM 支持（默认 ON）
#   -DBUILD_TESTING=ON|OFF                         构建并注册测试（默认 OFF）
#   -DCROSS_COMPILE_WINDOWS=ON                     交叉编译 Windows 目标
#   -DCROSS_COMPILE_TARGET=<target>                指定交叉编译目标
# =============================================================================

cmake_minimum_required(VERSION 3.28)

# =============================================================================
# 跨平台编译配置
# =============================================================================

option(CROSS_COMPILE_WINDOWS "Cross compile for Windows" OFF)
set(CROSS_COMPILE_TARGET "" CACHE STRING "Cross compilation target (e.g., x86_64-w64-mingw32)")

if(CROSS_COMPILE_WINDOWS OR CROSS_COMPILE_TARGET)
    message(STATUS "🔧 配置跨平台编译...")

    if(NOT CROSS_COMPILE_TARGET)
        set(MINGW_TARGETS
            "x86_64-w64-mingw32"
            "i686-w64-mingw32"
            "x86_64-w64-mingw32-gcc"
        )

        foreach(target ${MINGW_TARGETS})
            find_program(MINGW_COMPILER ${target}-gcc)
            if(MINGW_COMPILER)
                set(CROSS_COMPILE_TARGET ${target})
                message(STATUS "   🎯 自动检测到交叉编译工具链: ${target}")
                break()
            endif()
        endforeach()

        if(NOT CROSS_COMPILE_TARGET)
            message(FATAL_ERROR "❌ 未找到Windows交叉编译工具链！请安装 mingw-w64")
        endif()
    endif()

    set(CMAKE_SYSTEM_NAME Windows)
    set(CMAKE_C_COMPILER ${CROSS_COMPILE_TARGET}-gcc)
    set(CMAKE_CXX_COMPILER ${CROSS_COMPILE_TARGET}-g++)
    set(CMAKE_RC_COMPILER ${CROSS_COMPILE_TARGET}-windres)

    set(CMAKE_FIND_ROOT_PATH /usr/${CROSS_COMPILE_TARGET})
    set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

    message(STATUS "   ✅ Windows交叉编译配置完成")
    message(STATUS "   🔨 C++ 编译器: ${CMAKE_CXX_COMPILER}")
    set(TARGET_PLATFORM "Windows")
else()
    set(TARGET_PLATFORM "Native")
endif()

# =============================================================================
# 版本与项目定义
# =============================================================================

set(PROJECT_VERSION_MAJOR 1)
set(PROJECT_VERSION_MINOR 0)
set(PROJECT_VERSION_PATCH 0)
set(PROJECT_VERSION_SUFFIX "")

if(PROJECT_VERSION_SUFFIX)
    set(PROJECT_VERSION_FULL "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}-${PROJECT_VERSION_SUFFIX}")
else()
    set(PROJECT_VERSION_FULL "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}")
endif()

project(utxo_interpreter
    VERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}
    DESCRIPTION "AtomicProof Interpreter."
    LANGUAGES CXX
)

set(EXECUTABLE_NAME "utxo_Interpreter")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Choose the type of build." FORCE)
endif()
set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "MinSizeRel" "RelWithDebInfo")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# =============================================================================
# 上游 AtomicProofCompiler 源码库依赖
# =============================================================================

set(APC_SOURCE_DIR "" CACHE PATH "Path to upstream AtomicProofCompiler source tree")
if(NOT APC_SOURCE_DIR)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../AtomicProofCompiler/CMakeLists.txt")
        get_filename_component(APC_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../AtomicProofCompiler" ABSOLUTE)
    else()
        set(APC_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../AtomicProofCompiler")
    endif()
endif()

if(NOT EXISTS "${APC_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR
        "AtomicProofCompiler source tree not found at: ${APC_SOURCE_DIR}\n"
        "Pass -DAPC_SOURCE_DIR=/path/to/AtomicProofCompiler")
endif()

message(STATUS "🔗 链接上游 AtomicProofCompiler: ${APC_SOURCE_DIR}")

# 优先复用上游已缓存的第三方依赖，避免离线环境重复下载
if(NOT JSON_LOCAL_PATH AND NOT USE_SYSTEM_JSON)
    if(EXISTS "${APC_SOURCE_DIR}/build/_deps/json-src/single_include/nlohmann/json.hpp")
        set(JSON_LOCAL_PATH "${APC_SOURCE_DIR}/build/_deps/json-src" CACHE PATH "Path to local nlohmann/json library")
    elseif(EXISTS "${CMAKE_BINARY_DIR}/_deps/json-src/single_include/nlohmann/json.hpp")
        set(JSON_LOCAL_PATH "${CMAKE_BINARY_DIR}/_deps/json-src" CACHE PATH "Path to local nlohmann/json library")
    endif()
endif()

if(NOT APC_SECP256K1_SOURCE_DIR)
    if(EXISTS "${APC_SOURCE_DIR}/build/_deps/apc_secp256k1-src/CMakeLists.txt")
        set(APC_SECP256K1_SOURCE_DIR "${APC_SOURCE_DIR}/build/_deps/apc_secp256k1-src" CACHE PATH "Local libsecp256k1 source tree")
    endif()
endif()

option(BUILD_DEBUGGER "Build debugger support" ON)
option(BUILD_TESTING "Build test executables and register tests" OFF)

# 引入上游编译器静态库目标，但不拉入上游的测试树
set(APC_INTERPRETER_BUILD_TESTING "${BUILD_TESTING}")
set(BUILD_TESTING OFF)
set(APC_STDLIB_INSTALL_DIR "share/apc/stdlib")
set(APC_DEFAULT_STDLIB_PATH "${APC_SOURCE_DIR}/stdlib")
add_subdirectory("${APC_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/apc_compiler" EXCLUDE_FROM_ALL)
set(BUILD_TESTING "${APC_INTERPRETER_BUILD_TESTING}")

# =============================================================================
# Git 信息（本仓库）
# =============================================================================

if(COMMAND apc_track_git_revision)
    apc_track_git_revision()
endif()

execute_process(
    COMMAND git rev-parse HEAD
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_COMMIT_HASH
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT GIT_COMMIT_HASH)
    set(GIT_COMMIT_HASH "unknown")
endif()

execute_process(
    COMMAND git rev-parse --abbrev-ref HEAD
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_BRANCH_NAME
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT GIT_BRANCH_NAME)
    set(GIT_BRANCH_NAME "unknown")
endif()

add_compile_definitions(
    BUILD_TYPE="${CMAKE_BUILD_TYPE}"
    EXECUTABLE_NAME="${EXECUTABLE_NAME}"
    PROJECT_VERSION="${PROJECT_VERSION_FULL}"
    PROJECT_DESCRIPTION="${PROJECT_DESCRIPTION}"
    GIT_COMMIT_HASH="${GIT_COMMIT_HASH}"
    GIT_BRANCH_NAME="${GIT_BRANCH_NAME}"
)

if(BUILD_DEBUGGER)
    add_compile_definitions(ENABLE_DEBUGGER)
endif()

find_library(READLINE_LIBRARY NAMES readline libreadline.so.8)
if(READLINE_LIBRARY)
    message(STATUS "✅ 找到 readline: ${READLINE_LIBRARY}")
else()
    message(STATUS "⚠️  未找到 readline，REPL 将使用基础 getline 输入")
endif()

# =============================================================================
# Interpreter 独有模块与目标
# =============================================================================

set(INTERPRETER_DEBUGGER_SOURCES "")
if(BUILD_DEBUGGER)
    set(INTERPRETER_DEBUGGER_SOURCES
        src/interpreter/bytecode_runner.cpp
        src/interpreter/transaction_data_loader.cpp
    )
endif()

set(CORE_SOURCES
    src/crypto/hash_utils.cpp
    src/interpreter/ast_interpreter.cpp
    src/interpreter/ast_self_test.cpp
    src/interpreter/builtin_runtime.cpp
    src/interpreter/cli_help.cpp
    src/interpreter/environment.cpp
    src/interpreter/function_selection.cpp
    src/interpreter/runtime_argument.cpp
    src/interpreter/runtime_codec.cpp
    src/interpreter/runtime_context.cpp
    src/interpreter/runtime_error.cpp
    src/interpreter/runtime_self_test.cpp
    src/interpreter/runtime_slot.cpp
    src/interpreter/runtime_value.cpp
    src/interpreter/transaction_context.cpp
    src/repl/repl_session.cpp
    src/repl/repl_shell.cpp
    ${INTERPRETER_DEBUGGER_SOURCES}
)

set(COMPILER_REPL_SOURCES
    src/compiler_repl/compiler_driver.cpp
    src/compiler_repl/repl_session.cpp
    src/compiler_repl/cell_compiler.cpp
    src/compiler_repl/magic_commands.cpp
    src/compiler_repl/repl_frontend.cpp
)

add_library(apc_core STATIC ${CORE_SOURCES} ${COMPILER_REPL_SOURCES})
target_include_directories(apc_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_options(apc_core PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
)

target_link_libraries(apc_core PUBLIC apc_compiler_core)
if(BUILD_DEBUGGER)
    target_link_libraries(apc_core PUBLIC apc_debugger_core)
endif()
if(READLINE_LIBRARY)
    target_compile_definitions(apc_core PUBLIC APC_ENABLE_READLINE)
    target_link_libraries(apc_core PUBLIC ${READLINE_LIBRARY})
endif()

add_executable(${EXECUTABLE_NAME} main.cpp)
target_link_libraries(${EXECUTABLE_NAME} PRIVATE apc_core)
target_compile_options(${EXECUTABLE_NAME} PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
)

# Stdlib 来自上游 AtomicProofCompiler/stdlib
install(DIRECTORY "${APC_SOURCE_DIR}/stdlib/"
        DESTINATION "${APC_STDLIB_INSTALL_DIR}"
        FILES_MATCHING PATTERN "*.ct")
target_compile_definitions(apc_core PUBLIC
    APC_DEFAULT_STDLIB_PATH="${APC_DEFAULT_STDLIB_PATH}")

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(test)
endif()

message(STATUS "")
message(STATUS "🎉 ${PROJECT_NAME} 配置完成！")
message(STATUS "   🔗 上游编译器源码: ${APC_SOURCE_DIR}")
message(STATUS "   📁 可执行文件将生成到: ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
message(STATUS "")
