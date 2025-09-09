# 动态设置vcpkg工具链路径，支持CI/CD环境
# 这一行必须在 project() 命令之前
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VCPKG_ROOT})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake")
  elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vcpkg/scripts/buildsystems/vcpkg.cmake")
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/vcpkg/scripts/buildsystems/vcpkg.cmake")
  elseif(EXISTS "/home/lajenunesse/vcpkg/scripts/buildsystems/vcpkg.cmake")
    set(CMAKE_TOOLCHAIN_FILE "/home/lajenunesse/vcpkg/scripts/buildsystems/vcpkg.cmake")
  endif()
endif()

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
find_package(libpqxx CONFIG REQUIRED)
find_package(redis++ CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(opentelemetry-cpp CONFIG REQUIRED)
find_package(CURL REQUIRED)
find_package(Stb REQUIRED)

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
    src/base/DatabaseService.cpp           # <-- 【Phase 4 新增】
    src/base/CacheService.cpp              # <-- 【Phase 4 新增】
    src/base/HealthCheckService.cpp        # <-- 【新增】
    src/base/ServiceContainer.cpp          # <-- 【热重载新增】
    src/base/ConfigWatchService.cpp        # <-- 【热重载新增】
    src/base/HotReloadableConfig.cpp       # <-- 【热重载新增】
    src/base/JwtUtils.cpp                  # <-- 【Phase 5 安全新增】
    src/base/SecurityService.cpp           # <-- 【Phase 5 安全新增】
    src/base/SecurityMiddleware.cpp        # <-- 【Phase 5 安全新增】
    src/base/OpenTelemetryManager.cpp      # <-- 【Phase 6.3 追踪新增】
    src/base/EnhancedHttpTracingMiddleware.cpp  # <-- 【Phase 6.3 增强追踪新增】
    src/base/PerformanceManager.cpp        # <-- 【Phase 6.4 性能优化新增】
    src/base/CpuAffinityOptimizer.cpp      # <-- 【Phase 6.4 性能优化新增】
    src/base/MetricsPublisher.cpp          # <-- 【Phase 7 实时监控新增】
    src/base/ChatWebSocketHandler.cpp      # <-- 【Phase 8 聊天功能新增】
    src/base/ChatMessageService.cpp        # <-- 【Phase 8 聊天功能新增】
    src/base/GroupChatService.cpp          # <-- 【Phase 8 Week 3-4 群组聊天新增】
    src/base/ChatSessionService.cpp        # <-- 【Phase 8 Week 5-6 会话管理新增】
    src/base/FileTransferService.cpp       # <-- 【Phase 8 Week 7-8 文件传输新增】
    src/base/ImageProcessingService.cpp    # <-- 【Phase 8 Week 9-10 图像处理新增】
    # src/base/RealTimeImagePreviewService.cpp # <-- 【Phase 8 Week 11-12 实时预览新增】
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
    src/net/HttpCompressionMiddleware.cpp  # <-- 【Phase 6 压缩新增】
    src/net/HttpPerformanceOptimizer.cpp   # <-- 【Phase 6.4 HTTP优化新增】
    src/net/WebSocketFrame.cpp             # <-- 【Phase 6.4 WebSocket新增】
    src/net/WebSocketManager.cpp           # <-- 【Phase 6.4 WebSocket新增】
    src/net/WebSocketConnection.cpp        # <-- 【Phase 6.4 WebSocket新增】
    src/net/WebSocketMetricsHandler.cpp    # <-- 【Phase 7 实时监控新增】
)

target_include_directories(my_server_app PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${Stb_INCLUDE_DIR}
)

target_link_libraries(my_server_app PRIVATE 
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    OpenSSL::SSL
    OpenSSL::Crypto
    libpqxx::pqxx
    redis++::redis++_static
    ZLIB::ZLIB
    opentelemetry-cpp::api
    opentelemetry-cpp::sdk
    opentelemetry-cpp::ext
    opentelemetry-cpp::logs
    opentelemetry-cpp::ostream_span_exporter
    opentelemetry-cpp::otlp_http_exporter
    opentelemetry-cpp::zipkin_trace_exporter
    uuid  # WebSocket需要UUID生成
)

# 自动复制配置文件到构建目录
configure_file(${CMAKE_SOURCE_DIR}/server.json ${CMAKE_BINARY_DIR}/server.json COPYONLY)
configure_file(${CMAKE_SOURCE_DIR}/server.crt ${CMAKE_BINARY_DIR}/server.crt COPYONLY)
configure_file(${CMAKE_SOURCE_DIR}/server.key ${CMAKE_BINARY_DIR}/server.key COPYONLY)

# --- 测试部分 ---
enable_testing()

add_executable(my_server_tests
    tests/thread_pool_test.cpp
    tests/service_container_test.cpp         # <-- 【新增】
    tests/metrics_test.cpp                   # <-- 【新增】
    tests/structured_logging_test.cpp        # <-- 【新增】
    tests/config_error_handling_test.cpp     # <-- 【配置错误处理测试】
    tests/opentelemetry_integration_test.cpp # <-- 【Phase 6.3 OpenTelemetry测试】
    tests/websocket_test.cpp                 # <-- 【Phase 6.4 WebSocket测试】
    tests/phase7_metrics_test.cpp            # <-- 【Phase 7 实时监控测试】
    tests/simple_realtime_test.cpp           # <-- 【Phase 7 简化实时测试】
    tests/chat_message_test.cpp              # <-- 【Phase 8 聊天功能测试】
    # Phase 8 Week 3-4: Group Chat Tests
    tests/group_chat_simple_test.cpp
    # Phase 8 Week 5-6: Session Management Tests
    tests/chat_session_test.cpp
    # Phase 8 Week 7-8: File Transfer Tests
    tests/file_transfer_test.cpp
    # Phase 8 Week 9-10: Image Processing Tests
    tests/image_processing_test.cpp
    # Phase 8 Week 11-12: Real-time Preview Tests
    # tests/realtime_image_preview_test.cpp  # 暂时禁用，需要修复构造函数问题
    tests/simple_realtime_preview_test.cpp
    src/base/thread_pool/ThreadPool.cpp
    src/base/UserAuthService.cpp             # <-- 【新增】
    src/base/ApplicationService.cpp          # <-- 【新增】
    src/base/MetricsService.cpp              # <-- 【新增】
    src/base/HttpMetricsMiddleware.cpp       # <-- 【新增】
    src/base/TraceContext.cpp                # <-- 【新增】
    src/base/StructuredLogger.cpp            # <-- 【新增】
    src/base/DatabaseService.cpp             # <-- 【Phase 4 新增】
    src/base/CacheService.cpp                # <-- 【Phase 4 新增】
    src/base/HealthCheckService.cpp          # <-- 【新增】
    src/base/ServiceContainer.cpp            # <-- 【热重载新增】
    src/base/ConfigWatchService.cpp          # <-- 【热重载新增】
    src/base/HotReloadableConfig.cpp         # <-- 【热重载新增】
    src/base/JwtUtils.cpp                    # <-- 【Phase 5 安全新增】
    src/base/SecurityService.cpp             # <-- 【Phase 5 安全新增】
    src/base/SecurityMiddleware.cpp          # <-- 【Phase 5 安全新增】
    src/base/OpenTelemetryManager.cpp        # <-- 【Phase 6.3 追踪新增】
    src/base/EnhancedHttpTracingMiddleware.cpp    # <-- 【Phase 6.3 增强追踪新增】
    src/base/PerformanceManager.cpp          # <-- 【Phase 6.4 性能优化新增】
    src/base/CpuAffinityOptimizer.cpp        # <-- 【Phase 6.4 性能优化新增】
    src/base/ChatWebSocketHandler.cpp        # <-- 【Phase 8 聊天功能新增】
    src/base/ChatMessageService.cpp          # <-- 【Phase 8 聊天功能新增】
    src/base/GroupChatService.cpp            # <-- 【Phase 8 Week 3-4 群组聊天新增】
    src/base/ChatSessionService.cpp          # <-- 【Phase 8 Week 5-6 会话管理新增】
    src/base/FileTransferService.cpp         # <-- 【Phase 8 Week 7-8 文件传输新增】
    src/base/ImageProcessingService.cpp      # <-- 【Phase 8 Week 9-10 图像处理新增】
    # src/base/RealTimeImagePreviewService.cpp # <-- 【Phase 8 Week 11-12 实时预览新增】
    src/net/InetAddress.cpp                  # <-- 【网络基础】
    src/net/Socket.cpp                       # <-- 【网络基础】
    src/net/Channel.cpp                      # <-- 【网络基础】
    src/net/Buffer.cpp                       # <-- 【网络基础】
    src/net/EventLoop.cpp                    # <-- 【网络基础】
    src/net/EpollPoller.cpp                  # <-- 【网络基础】
    src/net/TcpConnection.cpp                # <-- 【网络基础】
    src/net/HttpContext.cpp                  # <-- 【HTTP解析】
    src/net/HttpRequest.cpp                  # <-- 【新增】
    src/net/HttpResponse.cpp                 # <-- 【新增】
    src/net/HttpCompressionMiddleware.cpp    # <-- 【Phase 6 HTTP压缩新增】
    src/net/HttpPerformanceOptimizer.cpp     # <-- 【Phase 6.4 HTTP优化新增】
    src/net/WebSocketFrame.cpp               # <-- 【Phase 6.4 WebSocket新增】
    src/net/WebSocketManager.cpp             # <-- 【Phase 6.4 WebSocket新增】
    src/net/WebSocketConnection.cpp          # <-- 【Phase 6.4 WebSocket新增】
)

target_include_directories(my_server_tests PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${Stb_INCLUDE_DIR}
)

target_link_libraries(my_server_tests PRIVATE 
    GTest::gtest 
    GTest::gtest_main
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    OpenSSL::SSL
    OpenSSL::Crypto
    libpqxx::pqxx
    redis++::redis++_static
    ZLIB::ZLIB
    opentelemetry-cpp::api
    opentelemetry-cpp::sdk
    opentelemetry-cpp::ext
    opentelemetry-cpp::logs
    opentelemetry-cpp::ostream_span_exporter
    opentelemetry-cpp::otlp_http_exporter
    opentelemetry-cpp::zipkin_trace_exporter
    uuid  # WebSocket需要UUID生成
    CURL::libcurl # <-- 新增，为集成测试提供HTTP客户端能力
)

include(GoogleTest)
gtest_discover_tests(my_server_tests)

# --- 性能测试部分 ---
add_executable(baseline_test
    tests/performance/baseline_test.cpp
    tests/performance/PerformanceBenchmark.cpp
)

target_include_directories(baseline_test PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/performance
)

target_link_libraries(baseline_test PRIVATE 
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    CURL::libcurl
)