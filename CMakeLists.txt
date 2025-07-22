# CMake 最低版本要求，必须是文件的第一个有效命令
cmake_minimum_required(VERSION 3.20)

# 定义项目名称和语言
project(my_server CXX)

# 设置 C++ 标准
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 通过 vcpkg 查找依赖包 (现代 CMake 的推荐做法)
find_package(spdlog REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(GTest REQUIRED)
find_package(fmt REQUIRED)

# 设置头文件包含目录
include_directories(
    src
    # 如果 gtest 不是系统安装的，可能需要指定 gtest 的 include 目录
    # ${GTest_INCLUDE_DIRS}
)

# =================================================================
# 添加 simple_http_test 程序 (你正在调试的)
# =================================================================
add_executable(simple_http_test
    simple_http_test.cpp
    src/net/TcpServer.cpp
    src/net/Acceptor.cpp
    src/net/EventLoop.cpp
    src/net/EventLoopThread.cpp
    src/net/EventLoopThreadPool.cpp
    src/net/TcpConnection.cpp
    src/net/Channel.cpp
    src/net/EpollPoller.cpp
    src/net/Socket.cpp
    src/net/Buffer.cpp
    src/http/HttpRequest.cpp
    src/http/HttpResponse.cpp
    src/http/HttpContext.cpp
    src/http/HttpRouter.cpp
    src/net/InetAddress.cpp
    src/base/ErrorHandler.cpp # 你之前的 g++ 命令漏掉了这个
    src/base/Config.cpp       # 根据你的其他文件，这个也可能需要
    src/base/thread_pool/ThreadPool.cpp
)

# 为 simple_http_test 链接依赖库
# 注意这里用的是 spdlog::spdlog, OpenSSL::SSL 这样的目标(target)
# 这是 find_package 之后更推荐的用法，比 -lspdlog 更稳妥
target_link_libraries(simple_http_test PRIVATE
    pthread
    spdlog::spdlog
    OpenSSL::SSL
    OpenSSL::Crypto
    fmt::fmt
)

# =================================================================
# 添加其他的演示程序和测试
# 你可以根据需要取消注释或修改
# =================================================================

# 业务线程池演示程序
add_executable(demo_business_thread_pool
    demo_business_thread_pool.cpp
    src/base/BusinessService.cpp
    src/base/thread_pool/ThreadPool.cpp
    src/net/TcpServer.cpp
    src/net/Acceptor.cpp
    src/net/EventLoop.cpp
    src/net/EventLoopThread.cpp
    src/net/EventLoopThreadPool.cpp
    src/net/TcpConnection.cpp
    src/net/Channel.cpp
    src/net/EpollPoller.cpp
    src/net/Socket.cpp
    src/net/Buffer.cpp
    src/http/HttpRequest.cpp
    src/http/HttpResponse.cpp
    src/http/HttpContext.cpp
    src/http/HttpRouter.cpp
    src/net/InetAddress.cpp
    src/base/ErrorHandler.cpp
    src/base/Config.cpp
)

target_link_libraries(demo_business_thread_pool PRIVATE
    pthread
    spdlog::spdlog
    OpenSSL::SSL
    OpenSSL::Crypto
    fmt::fmt
    nlohmann_json::nlohmann_json
)

# enable_testing()
# add_executable(my_server_tests ...)
# target_link_libraries(my_server_tests PRIVATE ...)
# gtest_discover_tests(my_server_tests)