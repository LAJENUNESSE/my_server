# Demo 演示程序

本目录包含了各种功能演示程序，用于展示服务器框架的各项特性。

## 演示程序列表

### 1. 业务线程池演示
- **文件**: `demo_business_thread_pool_v2.cpp` (推荐)
- **编译**: `g++ -std=c++20 -I../src -I../include demo_business_thread_pool_v2.cpp ../src/net/*.cpp ../src/base/thread_pool/*.cpp ../src/http/*.cpp ../src/base/BusinessService.cpp ../src/base/ErrorHandler.cpp -lpthread -lssl -lcrypto -lfmt -lspdlog -o demo_business_thread_pool_v2`
- **功能**: 演示IO线程与业务线程分离的异步处理机制
- **端点**:
  - `POST /api/login` - 异步登录（推荐）
  - `POST /api/login-sync` - 同步登录（对比用）
  - `POST /api/performance-test` - CPU密集型任务测试
  - `GET /health` - 健康检查

### 2. 配置管理演示
- **文件**: `demo_config_manager.cpp`
- **功能**: 演示配置文件加载、环境变量覆盖、热重载等功能
- **输出**: `demo_config_output.json`

### 3. 错误处理演示
- **文件**: `demo_error_handling.cpp`
- **功能**: 演示系统调用错误处理、网络错误处理、资源错误处理

### 4. 中间件框架演示
- **文件**: `demo_middleware_framework.cpp`
- **功能**: 演示CORS、日志、认证、限流等中间件

### 5. 静态文件服务演示
- **文件**: `demo_static_files.cpp`
- **功能**: 演示静态文件服务功能

### 7. 依赖注入系统演示 (Task 2.2) ⭐ 新增
- **文件**: `demo_dependency_injection_minimal.cpp`
- **编译**: `g++ -std=c++20 -I../src -o demo_di_minimal demo_dependency_injection_minimal.cpp`
- **功能**: 展示完整的依赖注入系统实现
- **特性**:
  - 服务容器管理
  - 服务生命周期控制 (Singleton/Transient/Scoped)
  - 类型安全的服务解析
  - 认证、日志、缓存服务示例
  - 接口与实现分离

### 6. 简单HTTP测试
- **文件**: `simple_http_test.cpp`
- **功能**: 基础HTTP服务器测试

## 编译说明

大部分demo需要链接以下库：
```bash
-lpthread -lssl -lcrypto -lfmt -lspdlog
```

包含路径：
```bash
-I../src -I../include
```

## 已弃用的文件

- `demo_business_thread_pool.cpp` - 已被v2版本替代

## 使用建议

1. **学习异步处理**: 从 `demo_business_thread_pool_v2.cpp` 开始
2. **了解配置系统**: 运行 `demo_config_manager.cpp`
3. **掌握错误处理**: 查看 `demo_error_handling.cpp`
4. **理解中间件**: 研究 `demo_middleware_framework.cpp`

每个demo都是独立的，可以单独编译和运行。
