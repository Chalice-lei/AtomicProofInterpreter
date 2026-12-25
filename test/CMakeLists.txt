set(APC_TEST_INTERPRETER "$<TARGET_FILE:${EXECUTABLE_NAME}>")
find_program(APC_TEST_BASH_EXECUTABLE bash)
find_program(APC_TEST_PYTHON_EXECUTABLE python3)
if(NOT APC_TEST_BASH_EXECUTABLE)
    message(WARNING "未找到 bash，跳过 Shell 回归测试")
endif()
if(NOT APC_TEST_PYTHON_EXECUTABLE)
    message(WARNING "未找到 python3，跳过依赖 Python 的回归测试")
endif()

function(apc_add_shell_test name script)
    cmake_parse_arguments(ARG "BASH_ONLY" "" "ARGS" ${ARGN})
    if(NOT APC_TEST_BASH_EXECUTABLE OR (NOT ARG_BASH_ONLY AND NOT APC_TEST_PYTHON_EXECUTABLE))
        return()
    endif()

    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -E env
            "APC_COMPILER=${APC_TEST_INTERPRETER}"
            "APC_INTERPRETER=${APC_TEST_INTERPRETER}"
            "APC_BUILD_DEBUGGER=$<BOOL:${BUILD_DEBUGGER}>"
            "APC_STDLIB_PATH=${APC_SOURCE_DIR}/stdlib"
            "${APC_TEST_BASH_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/${script}" ${ARG_ARGS}
    )
endfunction()

add_test(NAME runtime-self-test COMMAND ${EXECUTABLE_NAME} test runtime)
add_test(NAME ast-self-test COMMAND ${EXECUTABLE_NAME} test ast)
apc_add_shell_test(repl-smoke repl/run_repl_smoke.sh BASH_ONLY ARGS "${APC_TEST_INTERPRETER}")
apc_add_shell_test(ast-regression interpreter/run_ast_regression.sh BASH_ONLY)
apc_add_shell_test(global-constant-regression global_constants/run_global_constant_regression.sh
    ARGS "${APC_TEST_INTERPRETER}")
apc_add_shell_test(verify-builtin-regression compiler_regression/run_verify_regression.sh)
apc_add_shell_test(range-noelse-regression compiler_regression/run_range_noelse_regression.sh)

if(BUILD_DEBUGGER)
    apc_add_shell_test(debugger-regression debugger_regression/run_debugger_regression.sh)
    apc_add_shell_test(phase-chain-regression interpreter/run_phase_chain_regression.sh)
    if(APC_TEST_PYTHON_EXECUTABLE)
        add_test(NAME ast-bytecode-differential
            COMMAND ${CMAKE_COMMAND} -E env
                "APC_COMPILER=${APC_TEST_INTERPRETER}"
                "APC_STDLIB_PATH=${APC_SOURCE_DIR}/stdlib"
                "${APC_TEST_PYTHON_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/differential/run_ast_bytecode_differential.py"
        )
    endif()
endif()

# 迁入子目录后仍从构建根目录运行，保留原有的相对路径和日志位置。
get_directory_property(APC_TEST_NAMES TESTS)
set_tests_properties(${APC_TEST_NAMES} PROPERTIES WORKING_DIRECTORY "${PROJECT_BINARY_DIR}")
