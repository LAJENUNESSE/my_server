# 【终极绝招】在项目最开始就引入 vcpkg 工具链
# 这一行必须在 project() 命令之前
# set(CMAKE_TOOLCHAIN_FILE /home/lajenunesse/vcpkg/vcpkg/scripts/buildsystems/vcpkg.cmake)

cmake_minimum_required(VERSION 3.20)
project(my_server CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 查找依赖包
find_package(nlohmann_json 3.2.0 QUIET)
# find_package(PkgConfig REQUIRED)
# pkg_check_modules(GTEST REQUIRED gtest>=1.10.0)
# pkg_check_modules(GTEST_MAIN REQUIRED gtest_main>=1.10.0)
# find_package(spdlog CONFIG REQUIRED)
# find_package(nlohmann_json CONFIG REQUIRED)
# find_package(OpenSSL REQUIRED)

# --- 主程序部分 ---
# add_executable(my_server_app
#     src/main.cpp
#     src/base/thread_pool/ThreadPool.cpp
#     src/net/InetAddress.cpp
#     src/net/Socket.cpp
#     src/net/Channel.cpp
#     src/net/EpollPoller.cpp
#     src/net/EventLoop.cpp
#     src/net/EventLoopThread.cpp
#     src/net/EventLoopThreadPool.cpp
#     src/net/Acceptor.cpp
#     src/net/TcpConnection.cpp
#     src/net/TcpServer.cpp
#     src/net/Buffer.cpp
#     src/net/HttpRequest.cpp   # <-- 【新增】
#     src/net/HttpContext.cpp   # <-- 【新增】
#     src/net/HttpResponse.cpp
#     src/net/HttpRouter.cpp
# )

# target_include_directories(my_server_app PRIVATE 
#     ${CMAKE_CURRENT_SOURCE_DIR}/src
# )

# target_link_libraries(my_server_app PRIVATE 
#     # spdlog::spdlog
#     # nlohmann_json::nlohmann_json
#     # OpenSSL::SSL
#     # OpenSSL::Crypto
# )

# --- 演示程序 ---
add_executable(demo_static_files
    demo_static_files.cpp
    src/http/HttpRequest.cpp
    src/http/HttpResponse.cpp
    src/http/HttpRouter.cpp
    src/net/InetAddress.cpp
)

target_include_directories(demo_static_files PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# 错误处理演示程序
add_executable(demo_error_handling
    demo_error_handling.cpp
    src/base/ErrorHandler.cpp
    src/net/Socket.cpp
    src/net/InetAddress.cpp
)

target_include_directories(demo_error_handling PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# 配置管理演示程序
add_executable(demo_config_manager
    demo_config_manager.cpp
    src/base/Config.cpp
)

target_include_directories(demo_config_manager PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# 中间件框架演示程序
add_executable(demo_middleware_framework
    demo_middleware_framework.cpp
)

target_include_directories(demo_middleware_framework PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# --- 测试部分 ---
enable_testing()

add_executable(my_server_tests
    tests/thread_pool_test.cpp
    tests/buffer_test.cpp
    tests/http_context_test.cpp
    tests/http_router_test.cpp
    tests/static_file_service_test.cpp
    tests/error_handler_test.cpp
    tests/error_handling_integration_test.cpp
    tests/config_test.cpp
    tests/middleware_simple_test.cpp
    # 源文件
    src/base/thread_pool/ThreadPool.cpp
    src/base/ErrorHandler.cpp
    src/base/Config.cpp
    src/net/Buffer.cpp
    src/net/Socket.cpp
    src/http/HttpRequest.cpp
    src/http/HttpContext.cpp
    src/http/HttpResponse.cpp
    src/http/HttpRouter.cpp
    src/net/InetAddress.cpp  # Buffer 可能需要
)

target_include_directories(my_server_tests PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    /usr/include/gtest
)

target_link_libraries(my_server_tests PRIVATE 
    gtest
    gtest_main
    pthread
    # 根据nlohmann_json是否找到决定链接方式
    $<$<BOOL:${nlohmann_json_FOUND}>:nlohmann_json::nlohmann_json>
    # spdlog::spdlog
)

include(GoogleTest)
gtest_discover_tests(my_server_tests)