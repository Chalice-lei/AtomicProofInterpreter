# 文件名 foo_bar_test.cpp 对应构建目标 foo_bar_test 和 CTest 名称 foo-bar。
function(apc_add_unit_test source)
    get_filename_component(target "${source}" NAME_WE)
    string(REGEX REPLACE "_test$" "" name "${target}")
    string(REPLACE "_" "-" name "${name}")

    add_executable(${target} "${source}")
    target_link_libraries(${target} PRIVATE apc_core)
    add_test(NAME ${name} COMMAND ${target})
endfunction()

apc_add_unit_test(parser/parser_index_location_test.cpp)
apc_add_unit_test(parser/parser_compound_type_test.cpp)
apc_add_unit_test(bytecode/script_codec_ir_test.cpp)
apc_add_unit_test(bytecode/bytecode_materializer_test.cpp)
apc_add_unit_test(compiler_regression/typed_bytecode_pipeline_test.cpp)
apc_add_unit_test(compiler_regression/export_results_pass_test.cpp)
apc_add_unit_test(compiler_regression/bytecode_peephole_pass_test.cpp)
apc_add_unit_test(compiler_regression/range_plan_test.cpp)
apc_add_unit_test(compiler_regression/static_integer_evaluator_test.cpp)
apc_add_unit_test(compiler_regression/value_lifetime_analysis_test.cpp)
apc_add_unit_test(compiler_regression/ast_lifetime_planner_test.cpp)
apc_add_unit_test(bytecode/stack_permutation_planner_test.cpp)
apc_add_unit_test(bytecode/structured_if_tail_optimizer_test.cpp)
apc_add_unit_test(bytecode/delete_builtin_function_test.cpp)
apc_add_unit_test(compiler_regression/symbol_table_state_test.cpp)
apc_add_unit_test(compiler_regression/if_lowering_state_test.cpp)

if(BUILD_DEBUGGER)
    apc_add_unit_test(compiler_regression/bytecode_finalize_pass_test.cpp)
    apc_add_unit_test(debugger_regression/debug_info_validation_test.cpp)
    apc_add_unit_test(debugger_public_regression/debug_info_v2_test.cpp)
    apc_add_unit_test(debugger_public_regression/debugger_branch_provenance_test.cpp)
endif()

set(APC_TEST_INTERPRETER "$<TARGET_FILE:${EXECUTABLE_NAME}>")
find_program(APC_TEST_BASH_EXECUTABLE bash)
find_program(APC_TEST_PYTHON_EXECUTABLE python3)
if(NOT APC_TEST_BASH_EXECUTABLE)
    message(WARNING "未找到 bash，跳过 Shell 回归测试")
endif()
if(NOT APC_TEST_PYTHON_EXECUTABLE)
    message(WARNING "未找到 python3，跳过依赖 Python 的回归测试")
endif()

# 多数脚本用 python3 校验结果。同步自编译器的脚本通过适配器调用 compile 子命令。
function(apc_add_shell_test name script)
    cmake_parse_arguments(ARG "BASH_ONLY;COMPILER_CLI" "" "ARGS" ${ARGN})
    if(NOT APC_TEST_BASH_EXECUTABLE OR (NOT ARG_BASH_ONLY AND NOT APC_TEST_PYTHON_EXECUTABLE))
        return()
    endif()

    if(ARG_COMPILER_CLI)
        set(compiler "${CMAKE_CURRENT_SOURCE_DIR}/compiler_regression/compiler_cli_compat.sh")
    else()
        set(compiler "${APC_TEST_INTERPRETER}")
    endif()

    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -E env
            "APC_COMPILER=${compiler}"
            "APC_INTERPRETER=${APC_TEST_INTERPRETER}"
            "APC_BUILD_DEBUGGER=$<BOOL:${BUILD_DEBUGGER}>"
            "APC_STDLIB_PATH=${PROJECT_SOURCE_DIR}/stdlib"
            "${APC_TEST_BASH_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/${script}" ${ARG_ARGS}
    )
endfunction()

if(BUILD_DEBUGGER)
    apc_add_shell_test(debugger-regression debugger_regression/run_debugger_regression.sh)
endif()
add_test(NAME ast-self-test COMMAND ${EXECUTABLE_NAME} test ast)
apc_add_shell_test(repl-smoke repl/run_repl_smoke.sh BASH_ONLY ARGS "${APC_TEST_INTERPRETER}")
apc_add_shell_test(ast-regression interpreter/run_ast_regression.sh BASH_ONLY)
if(BUILD_DEBUGGER)
    apc_add_shell_test(compiler-regression compiler_regression/run_compiler_regression.sh)
endif()
apc_add_shell_test(compiler-sync-regression compiler_regression/run_compiler_sync_regression.sh COMPILER_CLI)
apc_add_shell_test(verify-builtin-regression compiler_regression/run_verify_regression.sh)
apc_add_shell_test(global-constant-regression global_constants/run_global_constant_regression.sh
    ARGS "${APC_TEST_INTERPRETER}")
if(BUILD_DEBUGGER)
    apc_add_shell_test(ownership-regression compiler_regression/run_ownership_regression.sh)
endif()
apc_add_shell_test(ownership-sync-regression compiler_regression/run_ownership_sync_regression.sh COMPILER_CLI)
if(BUILD_DEBUGGER)
    apc_add_shell_test(for-scope-regression compiler_regression/run_for_scope_regression.sh BASH_ONLY)
endif()
apc_add_shell_test(range-noelse-regression compiler_regression/run_range_noelse_regression.sh)
if(BUILD_DEBUGGER)
    apc_add_shell_test(stack-safety-regression compiler_regression/run_stack_safety_regression.sh)
    if(APC_TEST_PYTHON_EXECUTABLE)
        add_test(NAME ast-bytecode-differential
            COMMAND ${CMAKE_COMMAND} -E env
                "APC_COMPILER=${APC_TEST_INTERPRETER}"
                "${APC_TEST_PYTHON_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/differential/run_ast_bytecode_differential.py"
        )
    endif()
endif()

# 迁入子目录后仍从构建根目录运行，保留原有的相对路径和日志位置。
get_directory_property(APC_TEST_NAMES TESTS)
set_tests_properties(${APC_TEST_NAMES} PROPERTIES WORKING_DIRECTORY "${PROJECT_BINARY_DIR}")
