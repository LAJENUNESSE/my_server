# CMake 最低版本要求
cmake_minimum_required(VERSION 3.20)

# 项目名称和语言
project(my_server CXX)

# 设置 C++ 标准为 20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 查找依赖包 (通过 vcpkg)
find_package(spdlog CONFIG REQUIRED)
find_package(GTest CONFIG REQUIRED)

# --- 主程序部分 ---
add_executable(my_server_app
    src/main.cpp
    src/thread_pool/ThreadPool.cpp
    src/net/InetAddress.cpp
    src/net/Socket.cpp
    # 添加新的 Reactor 组件
    src/net/Channel.cpp
    src/net/EpollPoller.cpp
    src/net/EventLoop.cpp
    src/net/Acceptor.cpp
    src/net/EventLoopThread.cpp 
    src/net/TcpConnection.cpp   
    src/net/TcpServer.cpp   
    src/net/EventLoopThreadPool.cpp
    src/net/Buffer.cpp
)
# 添加头文件搜索路径
target_include_directories(my_server_app PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
# 链接 spdlog 库到主程序
target_link_libraries(my_server_app PRIVATE spdlog::spdlog)

# --- 测试部分 ---
enable_testing()

add_executable(my_server_tests
    tests/thread_pool_test.cpp
    src/thread_pool/ThreadPool.cpp
)
# 【关键修复】添加头文件搜索路径，这样 thread_pool_test.cpp 才能找到 ThreadPool.h
target_include_directories(my_server_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
# 链接 gtest 库到测试目标
target_link_libraries(my_server_tests PRIVATE GTest::gtest GTest::gmock GTest::gtest_main)

# 自动发现并添加测试
include(GoogleTest)
gtest_discover_tests(my_server_tests)