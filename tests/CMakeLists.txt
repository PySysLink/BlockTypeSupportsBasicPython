# The tests run with every Python from 3.11 on that is installed with its shared library.
# The matrix tests need NumPy, so they run with the environments given here.
set(PYSYSLINK_TEST_NUMPY_ENVIRONMENTS "" CACHE STRING
    "List of virtual environments with NumPy, one for each Python version to test")

find_package(fmt REQUIRED)

add_executable(python_block_test python_block_test.cpp)
target_include_directories(python_block_test PRIVATE ${PySysLinkBase_INCLUDE_DIRS})
target_link_libraries(python_block_test PRIVATE
    PySysLinkBase::PySysLinkBase
    /usr/lib64/libyaml-cpp.a
    fmt::fmt
    ${CMAKE_DL_LIBS})
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
    target_link_libraries(python_block_test PRIVATE stdc++fs)
endif()
add_dependencies(python_block_test BlockTypeSupportsBasicPythonSupport)

function(add_python_block_test name case version)
    add_test(NAME ${name} COMMAND python_block_test ${case}
        $<TARGET_FILE_DIR:BlockTypeSupportsBasicPythonSupport>
        ${CMAKE_CURRENT_SOURCE_DIR}/scripts ${version} ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

set(test_versions "")
foreach(minor RANGE 11 20)
    find_program(PYSYSLINK_TEST_PYTHON_3_${minor} python3.${minor})
    if(PYSYSLINK_TEST_PYTHON_3_${minor})
        execute_process(
            COMMAND ${PYSYSLINK_TEST_PYTHON_3_${minor}} -c
                "import ctypes; ctypes.CDLL('libpython3.${minor}.so.1.0')"
            RESULT_VARIABLE result ERROR_QUIET)
        if(result EQUAL 0)
            list(APPEND test_versions 3.${minor})
        endif()
    endif()
endforeach()
message(STATUS "Python versions to test: ${test_versions}")
if(NOT test_versions)
    message(WARNING "No Python with shared library found: the plugin will not be tested")
endif()

foreach(version IN LISTS test_versions)
    string(REPLACE "." "_" suffix ${version})
    set(environment ${CMAKE_CURRENT_BINARY_DIR}/environment_${version})
    add_test(NAME python_${version}_create_environment
        COMMAND ${PYSYSLINK_TEST_PYTHON_${suffix}}
            ${CMAKE_CURRENT_SOURCE_DIR}/create_environment.py ${environment})
    set_tests_properties(python_${version}_create_environment PROPERTIES
        FIXTURES_SETUP environment_${version})

    foreach(case values entry_points zero_crossings script_errors version_from_options running_interpreter print)
        add_python_block_test(python_${version}_${case} ${case} ${version})
    endforeach()
    set_tests_properties(python_${version}_print PROPERTIES
        PASS_REGULAR_EXPRESSION "text printed by the block")

    add_python_block_test(python_${version}_environment environment ${version} ${environment})
    set_tests_properties(python_${version}_environment PROPERTIES
        FIXTURES_REQUIRED environment_${version})

    foreach(other IN LISTS test_versions)
        if(NOT other STREQUAL version)
            add_python_block_test(python_${version}_then_${other} version_conflict ${version} ${other})
            add_python_block_test(python_${version}_invalid_selection_${other} invalid_selection
                ${version} ${CMAKE_CURRENT_BINARY_DIR}/environment_${other})
            set_tests_properties(python_${version}_invalid_selection_${other} PROPERTIES
                FIXTURES_REQUIRED environment_${other})
        endif()
    endforeach()
endforeach()

if(test_versions)
    list(GET test_versions -1 newest)
    add_python_block_test(python_newest_version newest_version ${newest})
endif()

foreach(environment IN LISTS PYSYSLINK_TEST_NUMPY_ENVIRONMENTS)
    execute_process(
        COMMAND ${environment}/bin/python -c "import sys; print('%d.%d' % sys.version_info[:2])"
        OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    add_python_block_test(python_${version}_matrices matrices ${version} ${environment})
endforeach()

# High-level blocks. Needs a Python with pysyslink_toolkit.
find_program(PYSYSLINK_TEST_TOOLKIT_PYTHON python3)
execute_process(
    COMMAND ${PYSYSLINK_TEST_TOOLKIT_PYTHON} -c "import pysyslink_toolkit"
    RESULT_VARIABLE result ERROR_QUIET OUTPUT_QUIET)
if(result EQUAL 0)
    add_test(NAME toolkit_python_plugin
        COMMAND ${PYSYSLINK_TEST_TOOLKIT_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/test_python_plugin.py)
    set_tests_properties(toolkit_python_plugin PROPERTIES ENVIRONMENT
        "PYTHON_BLOCK_TEST=$<TARGET_FILE:python_block_test>;PYTHON_BLOCK_PLUGIN_DIR=$<TARGET_FILE_DIR:BlockTypeSupportsBasicPythonSupport>")
else()
    message(STATUS "pysyslink_toolkit not found: the high-level blocks will not be tested")
endif()
