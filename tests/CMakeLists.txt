include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/release-1.12.1.zip
)
# For Windows: prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# The tests run with every Python from 3.11 on that is installed with its shared library.
# The matrix tests need NumPy, so they run with the environments given here.
set(PYSYSLINK_TEST_NUMPY_ENVIRONMENTS "" CACHE STRING
    "List of virtual environments with NumPy, one for each Python version to test")

find_package(Eigen3 REQUIRED NO_MODULE)
find_package(fmt REQUIRED)
find_package(spdlog REQUIRED)

add_executable(PythonTests Python_test.cpp)
target_include_directories(PythonTests PRIVATE ${PySysLinkBase_INCLUDE_DIRS})
target_link_libraries(PythonTests PRIVATE
    PySysLinkBase::PySysLinkBase gtest spdlog::spdlog_header_only Eigen3::Eigen yaml-cpp fmt::fmt ${CMAKE_DL_LIBS})
add_dependencies(PythonTests BlockTypeSupportsBasicPythonSupport)

function(add_python_test name case version)
    add_test(NAME ${name} COMMAND PythonTests --gtest_filter=Python.${case}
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

    foreach(case Values EntryPoints ZeroCrossings ScriptErrors VersionFromOptions RunningInterpreter Print)
        add_python_test(python_${version}_${case} ${case} ${version})
    endforeach()
    set_tests_properties(python_${version}_Print PROPERTIES
        PASS_REGULAR_EXPRESSION "text printed by the block")

    add_python_test(python_${version}_environment Environment ${version} ${environment})
    set_tests_properties(python_${version}_environment PROPERTIES
        FIXTURES_REQUIRED environment_${version})

    foreach(other IN LISTS test_versions)
        if(NOT other STREQUAL version)
            add_python_test(python_${version}_then_${other} VersionConflict ${version} ${other})
            add_python_test(python_${version}_invalid_selection_${other} InvalidSelection
                ${version} ${CMAKE_CURRENT_BINARY_DIR}/environment_${other})
            set_tests_properties(python_${version}_invalid_selection_${other} PROPERTIES
                FIXTURES_REQUIRED environment_${other})
        endif()
    endforeach()
endforeach()

if(test_versions)
    list(GET test_versions -1 newest)
    add_python_test(python_newest_version NewestVersion ${newest})
endif()

foreach(environment IN LISTS PYSYSLINK_TEST_NUMPY_ENVIRONMENTS)
    execute_process(
        COMMAND ${environment}/bin/python -c "import sys; print('%d.%d' % sys.version_info[:2])"
        OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    add_python_test(python_${version}_matrices Matrices ${version} ${environment})
endforeach()

find_package(Python3 COMPONENTS Interpreter)
execute_process(COMMAND ${Python3_EXECUTABLE} -c "import pytest, pysyslink_toolkit" RESULT_VARIABLE PYTHON_TESTS_ERROR ERROR_QUIET)
if(PYTHON_TESTS_ERROR EQUAL 0)
    add_test(NAME toolkit_plugin COMMAND ${Python3_EXECUTABLE} -m pytest -q -p no:cacheprovider ${CMAKE_CURRENT_SOURCE_DIR}/test_python_plugin.py)
    set_tests_properties(toolkit_plugin PROPERTIES ENVIRONMENT
        "PYTHONDONTWRITEBYTECODE=1;PYTHON_TESTS=$<TARGET_FILE:PythonTests>;PYTHON_PLUGIN_DIR=$<TARGET_FILE_DIR:BlockTypeSupportsBasicPythonSupport>")
else()
    message(STATUS "The tests of the toolkit plugin will not run, they need the Python packages pytest and pysyslink_toolkit")
endif()
