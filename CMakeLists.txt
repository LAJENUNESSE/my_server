# 【终极绝招】在项目最开始就引入 vcpkg 工具链
# 这一行必须在 project() 命令之前
set(CMAKE_TOOLCHAIN_FILE /home/liu69/vcpkg/scripts/buildsystems/vcpkg.cmake)

cmake_minimum_required(VERSION 3.20)
project(my_server CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 查找依赖包
find_package(spdlog CONFIG REQUIRED)
find_package(GTest CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)

# --- 主程序部分 ---
add_executable(my_server_app
    src/main.cpp
    src/base/thread_pool/ThreadPool.cpp
    src/base/UserAuthService.cpp           # <-- 【新增】
    src/base/ApplicationService.cpp        # <-- 【新增】
    src/base/MetricsService.cpp            # <-- 【新增】
    src/base/HttpMetricsMiddleware.cpp     # <-- 【新增】
    src/base/TraceContext.cpp              # <-- 【新增】
    src/base/StructuredLogger.cpp          # <-- 【新增】
    src/net/InetAddress.cpp
    src/net/Socket.cpp
    src/net/Channel.cpp
    src/net/EpollPoller.cpp
    src/net/EventLoop.cpp
    src/net/EventLoopThread.cpp
    src/net/EventLoopThreadPool.cpp
    src/net/Acceptor.cpp
    src/net/TcpConnection.cpp
    src/net/TcpServer.cpp
    src/net/Buffer.cpp
    src/net/HttpRequest.cpp   # <-- 【新增】
    src/net/HttpContext.cpp   # <-- 【新增】
    src/net/HttpResponse.cpp
    src/net/HttpRouter.cpp
)

target_include_directories(my_server_app PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(my_server_app PRIVATE 
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    OpenSSL::SSL
    OpenSSL::Crypto
)

# --- 测试部分 ---
enable_testing()

add_executable(my_server_tests
    tests/thread_pool_test.cpp
    tests/service_container_test.cpp         # <-- 【新增】
    tests/metrics_test.cpp                   # <-- 【新增】
    tests/structured_logging_test.cpp        # <-- 【新增】
    src/base/thread_pool/ThreadPool.cpp
    src/base/UserAuthService.cpp             # <-- 【新增】
    src/base/ApplicationService.cpp          # <-- 【新增】
    src/base/MetricsService.cpp              # <-- 【新增】
    src/base/HttpMetricsMiddleware.cpp       # <-- 【新增】
    src/base/TraceContext.cpp                # <-- 【新增】
    src/base/StructuredLogger.cpp            # <-- 【新增】
    src/net/HttpRequest.cpp                  # <-- 【新增】
    src/net/HttpResponse.cpp                 # <-- 【新增】
)

target_include_directories(my_server_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(my_server_tests PRIVATE 
    GTest::gtest 
    GTest::gtest_main
    spdlog::spdlog
    nlohmann_json::nlohmann_json
)

include(GoogleTest)
gtest_discover_tests(my_server_tests)