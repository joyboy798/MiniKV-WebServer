cmake_minimum_required(VERSION 3.16)
project(mini_kv_web_server VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

add_compile_options(
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wsign-conversion
)

add_library(server_core STATIC
    src/base/ThreadPool.cpp
    src/net/Buffer.cpp
    src/net/InetAddress.cpp
    src/net/SocketOps.cpp
    src/net/Channel.cpp
    src/net/EpollPoller.cpp
    src/net/PollPoller.cpp
    src/net/EventLoop.cpp
    src/net/TcpConnection.cpp
    src/net/TcpServer.cpp
    src/kv/KvStore.cpp
    src/http/HttpParser.cpp
    src/http/HttpServer.cpp
)

target_include_directories(server_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

find_package(Threads REQUIRED)
target_link_libraries(server_core PUBLIC Threads::Threads)

add_executable(kv_server apps/main.cpp)
target_link_libraries(kv_server PRIVATE server_core)

enable_testing()

foreach(test_name IN ITEMS test_unique_fd test_buffer test_thread_pool test_kv_store test_http_kv_e2e)
    add_executable(${test_name} tests/${test_name}.cpp)
    target_link_libraries(${test_name} PRIVATE server_core)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()
