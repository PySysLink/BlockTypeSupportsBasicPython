# Define the shared library
# Loaded by the simulator. It must not depend on Python: it loads the libpython of
# the selected version, and then the core library below.
add_library(BlockTypeSupportsBasicPythonSupport SHARED
            RegisterBlockFactories.cpp
            BlockFactoryPython.cpp
            LoggerInstance.cpp
            Paths.cpp
            PythonEnvironment.cpp
            PythonRuntime.cpp
            SimulationBlockPython.cpp
            )

# Calls the interpreter through the stable ABI of Python 3.11, so this single binary
# works with any later version. It is deliberately not linked to libpython.
# Its name must not start with "libBlockTypeSupports", or the simulator would load it.
add_library(PySysLinkPythonCore SHARED
            python_core/PythonCore.cpp
            python_core/SignalConversions.cpp
            )

# Only the headers are needed, from any version from 3.11 on.
find_package(Python3 3.11 REQUIRED COMPONENTS Development.Module)

include(FetchContent)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)


find_package(spdlog REQUIRED)
find_package(yaml-cpp REQUIRED)

add_library(yaml-cpp-static STATIC IMPORTED)

set_target_properties(yaml-cpp-static PROPERTIES
    IMPORTED_LOCATION "/usr/lib64/libyaml-cpp.a"
    INTERFACE_INCLUDE_DIRECTORIES "/usr/include"
)

find_package(fmt REQUIRED)


find_package(Eigen3 REQUIRED NO_MODULE)


# Include directories for header files
target_include_directories(BlockTypeSupportsBasicPythonSupport PUBLIC ${PySysLinkBase_INCLUDE_DIRS})

set(PYTHON_CORE_NAME "PySysLinkPythonCore-${PROJECT_VERSION}")

target_compile_definitions(BlockTypeSupportsBasicPythonSupport PRIVATE
    PYSYSLINK_PYTHON_CORE_FILENAME="${CMAKE_SHARED_LIBRARY_PREFIX}${PYTHON_CORE_NAME}${CMAKE_SHARED_LIBRARY_SUFFIX}"
)

target_compile_definitions(PySysLinkPythonCore PRIVATE Py_LIMITED_API=0x030B0000)

target_include_directories(PySysLinkPythonCore PRIVATE
    ${PySysLinkBase_INCLUDE_DIRS}
    ${Python3_INCLUDE_DIRS}
)

target_link_libraries(PySysLinkPythonCore PRIVATE Eigen3::Eigen)

set_target_properties(PySysLinkPythonCore PROPERTIES
    OUTPUT_NAME "${PYTHON_CORE_NAME}"
    CXX_VISIBILITY_PRESET hidden
)

target_link_options(PySysLinkPythonCore PRIVATE
    -static-libstdc++
    -static-libgcc
)

# The plugin looks for the core library in its own folder.
add_dependencies(BlockTypeSupportsBasicPythonSupport PySysLinkPythonCore)

target_link_libraries(BlockTypeSupportsBasicPythonSupport
    PRIVATE
        PySysLinkBase::PySysLinkBase
        yaml-cpp-static
        spdlog::spdlog_header_only
        fmt::fmt
        Eigen3::Eigen
        ${CMAKE_DL_LIBS}
)

set_target_properties(BlockTypeSupportsBasicPythonSupport PROPERTIES 
    POSITION_INDEPENDENT_CODE ON
    VERSION ${PROJECT_VERSION}
    IMPORTED_LOCATION "${CMAKE_INSTALL_PREFIX}${INSTALLED_DYNAMIC_LIB_NAME}.so"
    OUTPUT_NAME "${INSTALLED_DYNAMIC_LIB_NAME}"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

target_include_directories(BlockTypeSupportsBasicPythonSupport
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>  # Include path for the build tree
        $<INSTALL_INTERFACE:include>                   # Include path for the installed tree
)

target_link_options(BlockTypeSupportsBasicPythonSupport PRIVATE
    -static-libstdc++
    -static-libgcc
)
