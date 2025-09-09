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