# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build System and Commands

### Build Commands
```bash
# Build the project (from project root)
mkdir -p build && cd build
cmake ..
make -j$(nproc)

# Debug build
cmake -DCMAKE_BUILD_TYPE=Debug ..
make -j$(nproc)

# Release build  
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc)
```

### Test Commands
```bash
# Run all tests
cd build
./my_server_tests

# Run specific test suite
./my_server_tests --gtest_filter="ThreadPoolTest.*"
./my_server_tests --gtest_filter="*Metrics*"

# Run performance tests
./baseline_test
```

### Development Commands
```bash
# Start server (must run from project root, not build directory)
cd /path/to/my_server  # project root
./build/my_server_app

# Test endpoints
curl http://localhost:9999/health
curl http://localhost:9999/ready
curl http://localhost:9999/metrics

# Access diagnostic tools
# Open http://localhost:9999/diagnostic-tools.html in browser

# Format code (if clang-format is available)
find src -name "*.cpp" -o -name "*.h" | xargs clang-format -i
```

## Architecture Overview

### Core Components
- **ServiceContainer**: Dependency injection container supporting singleton and factory patterns
- **TcpServer**: High-performance TCP server with epoll-based event loop
- **HttpRouter**: Request routing and middleware system
- **WebSocketManager**: WebSocket connection management with chat functionality
- **MetricsService**: Prometheus-style metrics collection
- **DatabaseService**: PostgreSQL integration via libpqxx
- **CacheService**: Redis integration via redis-plus-plus
- **SecurityService**: JWT authentication and security middleware

### Directory Structure
- `src/base/`: Core business logic and services
- `src/net/`: Network layer (TCP, HTTP, WebSocket)
- `src/base/thread_pool/`: Thread pool implementation
- `tests/`: Unit and integration tests using Google Test
- `www/`: Frontend static files
- `examples/`: Standalone code examples
- `docs/`: Project documentation

### Key Design Patterns
- **Dependency Injection**: ServiceContainer manages service lifecycle
- **RAII**: All resources follow RAII principles for memory safety
- **Event-driven**: Reactor pattern with epoll for high concurrency
- **Middleware Pipeline**: HTTP requests pass through configurable middleware stack
- **Service Layer**: Business logic separated from network transport

### Services Architecture
Services are registered in `main.cpp:setupServices()` and injected throughout the application:

```cpp
auto container = std::make_shared<ServiceContainer>();
container->registerSingleton<MetricsService>(metricsService);
auto service = container->getService<MetricsService>();
```

### HTTP Pipeline
1. TcpServer accepts connections
2. HttpContext parses HTTP requests
3. HttpRouter dispatches to handlers
4. Middleware (metrics, security, compression) wraps handlers
5. HttpResponse serializes responses

### WebSocket Chat System
- ChatWebSocketHandler manages WebSocket connections
- ChatMessageService handles message persistence
- GroupChatService manages group conversations
- ChatSessionService handles session management
- FileTransferService supports file sharing
- ImageProcessingService handles image uploads

## Dependencies and Package Management

Uses vcpkg for C++ package management. Key dependencies:
- **nlohmann-json**: JSON processing
- **spdlog**: Structured logging
- **opentelemetry-cpp**: Distributed tracing
- **gtest**: Unit testing
- **libpqxx**: PostgreSQL client
- **redis-plus-plus**: Redis client
- **openssl**: TLS/SSL support
- **stb**: Image processing

## Configuration

Server configuration via `server.json`:
```json
{
    "port": 9999,
    "thread_num": 4,
    "rate_limit": {
        "capacity": 10.0,
        "rate": 1.0
    }
}
```

## Observability

### Structured Logging
Uses spdlog with JSON formatting:
```cpp
StructuredLogger::logWithFields(spdlog::level::info, 
    "HTTP request processed", 
    nlohmann::json{
        {"method", "GET"},
        {"path", "/api/users"}, 
        {"status_code", 200}
    });
```

### Metrics
Prometheus-style metrics available at `/metrics` endpoint. Automatic HTTP request metrics via HttpMetricsMiddleware.

### Health Checks
- `/health`: Basic liveness check
- `/ready`: Deep readiness check with dependency validation

## Testing Strategy

### Unit Tests
Located in `tests/` directory using Google Test framework. Tests cover individual components and services.

### Integration Tests
Some tests in the main test suite require a running server for end-to-end testing.

### Frontend Testing
All frontend testing consolidated in `diagnostic-tools.html` accessible at `http://localhost:9999/diagnostic-tools.html`.

## Common Patterns

### Adding New Services
1. Create service class in `src/base/`
2. Register in `setupServices()` in `main.cpp`
3. Add to CMakeLists.txt
4. Inject via ServiceContainer where needed

### Adding HTTP Endpoints
1. Add route in `HttpRouter` setup in `main.cpp`
2. Implement handler function
3. Wrap with middleware as needed

### WebSocket Handlers
Implement handlers by extending WebSocket-related base classes and registering with WebSocketManager.

## Important Notes

- **Always run server from project root directory**, not build directory, to ensure static files are served correctly
- **vcpkg dependencies are downloaded automatically** on first cmake configure (takes 10-30 minutes)
- **Tests include integration tests** that may require server to be running
- **WebSocket functionality requires UUID library** for connection management
- **Hot reload configuration** supported via ConfigWatchService for development

## C++ 优化技巧与开发风格

### 代码组织风格
基于项目中的 `MyCppOptimizationShowcase.cpp`，以下是推荐的 C++ 高级技术展示风格：

#### 文档结构规范
- **ASCII 艺术标题**: 文件头使用 ASCII 艺术增强视觉效果
- **技术分块**: 使用 `// ========================` 分隔不同技术展示
- **编号分类**: 按数字顺序组织技术点（1. 位运算、2. 查表法...）
- **优缺点标注**: 每个技术后用 ✅❌ emoji 标注优缺点和适用场景

#### 演示函数模式
```cpp
void demo_technique_name() {
    // 实现展示
    std::cout << "[Technique Name] Result\n";
}
// ✅ 优点：具体优势； ❌ 缺点：具体劣势
```

### Lambda 表达式偏好
优先使用 lambda 表达式，特别是在以下场景：

#### 立即调用 Lambda (IIFE)
```cpp
constexpr auto data = []{
    // 初始化逻辑
    return computed_value;
}();
```

#### constexpr Lambda 编译期计算
```cpp
constexpr auto lookup_table = []{
    std::array<int, SIZE> table{};
    // 编译期计算逻辑
    return table;
}();
```

### 现代 C++ 特性展示

#### 必须展示的技术
- **C++20 特性**: `consteval`、协程、概念
- **模板元编程**: CRTP、模板递归展开、SFINAE
- **编译期计算**: `constexpr`/`consteval` 函数和变量
- **类型安全**: `enum class`、强类型转换

#### 条件编译处理
```cpp
#if __cpp_lib_coroutine >= 201902L
    // C++20 协程代码
#else
    std::cout << "[Feature] Not supported by compiler\n";
#endif
```

### 性能优化技巧集合

#### 核心优化技术
1. **位运算与位域**: 使用位操作进行快速计算
2. **查表法**: 预计算查找表，O(1) 时间复杂度
3. **SWAR技术**: 在寄存器内模拟 SIMD 操作
4. **内存对齐**: 使用 `alignas` 避免 false sharing
5. **SIMD指令**: 使用内置函数进行向量化计算

#### 内存优化模式
```cpp
struct alignas(64) CacheLineAligned {
    std::atomic<T> data;
    char padding[64 - sizeof(std::atomic<T>)];
};
```

#### 编译器内置函数使用
```cpp
#ifdef __GNUC__
    int count = __builtin_popcount(value);
    int leading_zeros = __builtin_clz(value);
#endif
```

### 奇技淫巧分类

#### 实用技巧 ✅
- **constexpr 编译期计算**: 零运行时开销
- **CRTP 静态多态**: 零成本抽象
- **位运算优化**: 高效的标志位操作
- **查表法**: 适用于有限输入空间的快速查找

#### 炫技技巧 ⚡ (慎用)
- **XOR 交换**: 面试装X，无实际性能优势
- **Duff's Device**: 魔鬼循环展开，现代编译器更优
- **复杂位运算**: 可读性差，维护困难

#### 历史技巧 📚 (教学价值)
保留一些过时但有教学价值的技术，用于：
- 理解编译器优化原理
- 学习底层计算机原理
- 面试准备和技术讨论

### 代码注释风格

#### 技术说明使用中文
- 便于理解复杂概念
- 保持技术准确性
- 适合中文技术团队