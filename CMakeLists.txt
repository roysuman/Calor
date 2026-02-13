cmake_minimum_required(VERSION 3.15)

# --- 1. Policies & Project ---
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(CMAKE_POLICY_DEFAULT_CMP0048 NEW)
set(CMAKE_POLICY_DEFAULT_CMP0072 NEW)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)

project(Calor VERSION 1.0.0 LANGUAGES CXX)

# --- 2. Performance & Standards ---
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Default to Release mode for high-performance benchmarks
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# macOS specific optimization for Apple Silicon/Intel
if(APPLE)
    add_compile_options(-march=native -O3)
    # Ensure Homebrew path is searched for Protobuf/gRPC/OpenSSL
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew")
endif()

# --- 3. Homebrew Dependency Auto-Installer ---
if(APPLE)
    find_program(BREW_EXE brew)
    find_program(PROTOC_EXE protoc)
    if(BREW_EXE AND NOT PROTOC_EXE)
        message(STATUS "Protobuf/gRPC not found. Running: brew install protobuf grpc openssl")
        execute_process(
            COMMAND brew install protobuf grpc openssl
            RESULT_VARIABLE BREW_RESULT
        )
        if(NOT BREW_RESULT EQUAL 0)
            message(FATAL_ERROR "Homebrew install failed. Please run manually.")
        endif()
    endif()
endif()

# --- 4. FetchContent Dependencies (Third-Party Libs) ---
include(FetchContent)

# Zstd
FetchContent_Declare(
    zstd
    GIT_REPOSITORY https://github.com/facebook/zstd.git
    GIT_TAG v1.5.5
    SOURCE_SUBDIR build/cmake
)
set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_TESTS OFF CACHE BOOL "" FORCE)

# spdlog
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.x
)

# yaml-cpp
FetchContent_Declare(
    yaml-cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG yaml-cpp-0.7.0
)

FetchContent_MakeAvailable(zstd spdlog yaml-cpp)

# --- 5. Find System Packages (Protobuf, gRPC, OpenSSL) ---
find_package(protobuf CONFIG REQUIRED)
find_package(gRPC CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)

# --- 5.1. Protocol Buffer and gRPC Code Generation ---
# Define where the generated files will be placed
set(PROTO_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/proto_gen")
file(MAKE_DIRECTORY ${PROTO_GEN_DIR})

# List of .proto files
set(PROTO_FILES "${CMAKE_CURRENT_SOURCE_DIR}/include/calor/cluster.proto")

# Find protoc and grpc_cpp_plugin executables
find_program(PROTOC_EXECUTABLE NAMES protoc)
find_program(GRPC_CPP_PLUGIN_EXECUTABLE NAMES grpc_cpp_plugin)

if(NOT PROTOC_EXECUTABLE)
    message(FATAL_ERROR "protoc executable not found. Ensure Protobuf is installed.")
endif()
if(NOT GRPC_CPP_PLUGIN_EXECUTABLE)
    message(FATAL_ERROR "grpc_cpp_plugin executable not found. Ensure gRPC is installed.")
endif()

# Prepare lists for generated sources and headers
set(GENERATED_PROTO_SRCS "")
set(GENERATED_PROTO_HDRS "")

foreach(PROTO_FILE ${PROTO_FILES})
    get_filename_component(PROTO_BASE ${PROTO_FILE} NAME_WE)

    # Output paths for generated files
    set(PB_CC_FILE "${PROTO_GEN_DIR}/${PROTO_BASE}.pb.cc")
    set(PB_H_FILE "${PROTO_GEN_DIR}/${PROTO_BASE}.pb.h")
    set(GRPC_PB_CC_FILE "${PROTO_GEN_DIR}/${PROTO_BASE}.grpc.pb.cc")
    set(GRPC_PB_H_FILE "${PROTO_GEN_DIR}/${PROTO_BASE}.grpc.pb.h")

    # Generate C++ protobuf and gRPC files in a single command
    add_custom_command(
        OUTPUT ${PB_CC_FILE} ${PB_H_FILE} ${GRPC_PB_CC_FILE} ${GRPC_PB_H_FILE}
        COMMAND ${PROTOC_EXECUTABLE}
            -I "${CMAKE_CURRENT_SOURCE_DIR}/include/calor"
            --cpp_out=${PROTO_GEN_DIR}
            --grpc_out=${PROTO_GEN_DIR}
            --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN_EXECUTABLE}
            ${PROTO_FILE}
        DEPENDS ${PROTO_FILE}
        COMMENT "Generating C++ Protobuf/gRPC files for ${PROTO_BASE}"
        VERBATIM
    )

    list(APPEND GENERATED_PROTO_SRCS ${PB_CC_FILE} ${GRPC_PB_CC_FILE})
    list(APPEND GENERATED_PROTO_HDRS ${PB_H_FILE} ${GRPC_PB_H_FILE})
endforeach()

# This defines the target that Section 9 was looking for
add_custom_target(generate_proto ALL DEPENDS ${GENERATED_PROTO_SRCS} ${GENERATED_PROTO_HDRS})

# --- 6. File Traversal ---
# We use temporary lists to avoid overwriting generated files
file(GLOB_RECURSE DISCOVERED_SOURCES CONFIGURE_DEPENDS "src/*.cpp")
file(GLOB_RECURSE DISCOVERED_HEADERS CONFIGURE_DEPENDS "include/*.hpp")

# Filter out main.cpp from the library build
list(FILTER DISCOVERED_SOURCES EXCLUDE REGEX "src/main.cpp$")

# Combine hand-written and generated files
set(FINAL_LIB_SOURCES ${DISCOVERED_SOURCES} ${GENERATED_PROTO_SRCS})
set(FINAL_LIB_HEADERS ${DISCOVERED_HEADERS} ${GENERATED_PROTO_HDRS})

# --- 7. Calor Library ---
add_library(calor_lib STATIC ${FINAL_LIB_SOURCES} ${FINAL_LIB_HEADERS})

# Public Include Paths
target_include_directories(calor_lib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${PROTO_GEN_DIR}>
)

# SYSTEM includes for third-party libs to avoid namespace/warning issues
target_include_directories(calor_lib SYSTEM PRIVATE
    ${zstd_SOURCE_DIR}/lib
    ${yaml-cpp_SOURCE_DIR}/include
    ${OPENSSL_INCLUDE_DIR}
)

target_link_libraries(calor_lib PUBLIC
    libzstd_static
    spdlog::spdlog
    yaml-cpp::yaml-cpp
    protobuf::libprotobuf
    gRPC::grpc++
    gRPC::grpc++_reflection  # Critical for 'grpcpp/ext/proto_server_reflection_info.h'
    OpenSSL::SSL
    OpenSSL::Crypto
)

# --- 8. Auto-Format on Build ---
find_program(CLANG_FORMAT_EXE NAMES clang-format)
if(CLANG_FORMAT_EXE)
    add_custom_target(auto_format
        COMMAND ${CLANG_FORMAT_EXE} -i ${DISCOVERED_SOURCES} ${DISCOVERED_HEADERS} "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp"
        COMMENT "Auto-formatting Calor source code..."
    )
    add_dependencies(calor_lib auto_format)
endif()


# --- 9. Executables ---

# 9.1 Main Server Executable
add_executable(calor_server src/main.cpp)

# FORCE the include paths for the server executable
target_include_directories(calor_server PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${PROTO_GEN_DIR}
    /opt/homebrew/include  # Direct path for M-series Macs
    /usr/local/include     # Direct path for Intel Macs
)

# Crucial: Ensure the server waits for the Proto files to be generated
add_dependencies(calor_server generate_proto)

# Link using the namespaced targets which SHOULD carry their own include paths
target_link_libraries(calor_server PRIVATE 
    calor_lib 
    gRPC::grpc++
    gRPC::grpc++_reflection
    protobuf::libprotobuf
)

# 9.2 Benchmark Tool (Updated to ensure it also sees gRPC if needed)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/benchmark.cpp")
    add_executable(benchmark tests/benchmark.cpp)
    target_link_libraries(benchmark PRIVATE calor_lib)
endif()



# 9.3 Integration Test
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration_test.cpp")
    add_executable(integration_test tests/integration_test.cpp)
    find_package(Threads REQUIRED)
    target_link_libraries(integration_test PRIVATE 
        calor_lib 
        Threads::Threads
    )
endif()

# --- 10. Installation ---

# Install the static library
install(TARGETS calor_lib DESTINATION lib)

# Install the public headers
install(DIRECTORY include/ DESTINATION include)

# Optional: Install the generated proto headers as well
install(DIRECTORY ${PROTO_GEN_DIR}/ DESTINATION include/calor FILES_MATCHING PATTERN "*.h")

