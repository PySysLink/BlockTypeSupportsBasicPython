# Define the shared library
add_library(BlockTypeSupportsBasicPythonSupport SHARED RegisterBlockFactories.cpp
            RegisterBlockFactories.cpp
            LoggerInstance.cpp)

find_package(Python3 REQUIRED COMPONENTS Interpreter Development)


include(FetchContent)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)


find_package(spdlog REQUIRED)
find_package(fmt REQUIRED)

add_dependencies(BlockTypeSupportsBasicPythonSupport spdlog::spdlog)
target_link_libraries(BlockTypeSupportsBasicPythonSupport PRIVATE spdlog::spdlog)

find_package(Eigen3 REQUIRED NO_MODULE)

target_link_libraries(
    BlockTypeSupportsBasicPythonSupport
    PRIVATE Eigen3::Eigen
)


set(YAML_CPP_STATIC_LIBS TRUE)
find_package(yaml-cpp REQUIRED)

target_link_libraries(BlockTypeSupportsBasicPythonSupport PRIVATE PySysLinkBase::PySysLinkBase)
target_link_libraries(BlockTypeSupportsBasicPythonSupport PRIVATE yaml-cpp)

# Include directories for header files
target_include_directories(BlockTypeSupportsBasicPythonSupport PUBLIC ${PySysLinkBase_INCLUDE_DIRS})

target_include_directories(
    BlockTypeSupportsBasicPythonSupport PRIVATE
    ${Python3_INCLUDE_DIRS}
)

target_link_libraries(
    BlockTypeSupportsBasicPythonSupport PRIVATE
    ${Python3_LIBRARIES}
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
