# Define the shared library
# Loaded by the simulator. It must not depend on Python: it loads the libpython of
# the selected version, and then the core library below.
add_library(BlockTypeSupportsBasicPythonSupport SHARED
            RegisterBlockFactories.cpp
            BlockFactoryPython.cpp
            Paths.cpp
            PythonEnvironment.cpp
            PythonInstallation.cpp
            PythonRuntime.cpp
            SimulationBlockPython.cpp
            )

# Calls the interpreter through the stable ABI of Python 3.11, so this single binary
# works with any later version. In Linux it is deliberately not linked to libpython. A DLL
# needs all its symbols, so in Windows it is linked to python3.dll, that every version has.
# Its name must not start with "libBlockTypeSupports", or the simulator would load it.
add_library(PySysLinkPythonCore SHARED
            python_core/PythonCore.cpp
            python_core/SignalConversions.cpp
            )

# Only the headers are needed, from any version from 3.11 on.
if(WIN32 AND NOT DEFINED Python3_FIND_REGISTRY)
    # In the terminal of MSYS2, CMake would only search the Python of MSYS2. The one of python.org is in the registry
    set(Python3_FIND_REGISTRY FIRST)
endif()
find_package(Python3 3.11 REQUIRED COMPONENTS Development.Module)

include(FetchContent)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)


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

pysyslink_set_link_options(PySysLinkPythonCore)

if(WIN32)
    # The Python of python.org has it in its folder "libs". The one of MSYS2 needs another DLL.
    find_library(PYSYSLINK_PYTHON_STABLE_LIBRARY NAMES python3.lib
        HINTS ${Python3_LIBRARY_DIRS} ${Python3_INCLUDE_DIRS}/../libs NO_DEFAULT_PATH)
    if(NOT PYSYSLINK_PYTHON_STABLE_LIBRARY)
        message(FATAL_ERROR "python3.lib was not found next to the headers of Python (${Python3_INCLUDE_DIRS}). "
            "Install Python from python.org, and choose it with -DPython3_ROOT_DIR=<folder>")
    endif()
    target_link_libraries(PySysLinkPythonCore PRIVATE ${PYSYSLINK_PYTHON_STABLE_LIBRARY})
endif()

# The plugin looks for the core library in its own folder.
add_dependencies(BlockTypeSupportsBasicPythonSupport PySysLinkPythonCore)

target_link_libraries(BlockTypeSupportsBasicPythonSupport
    PRIVATE
        PySysLinkBase::PySysLinkBase
        Eigen3::Eigen
        ${CMAKE_DL_LIBS}
)

pysyslink_link_yaml_cpp(BlockTypeSupportsBasicPythonSupport)

# The log messages
pysyslink_link_logging(BlockTypeSupportsBasicPythonSupport)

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

pysyslink_set_link_options(BlockTypeSupportsBasicPythonSupport)
