# 🚀 My Server - 企业级C++ HTTP服务器

[![CI/CD Pipeline](https://github.com/LAJENUNESSE/my_server/actions/workflows/ci.yml/badge.svg)](https://github.com/LAJENUNESSE/my_server/actions/workflows/ci.yml)
[![Docker](https://img.shields.io/badge/docker-ready-blue)](https://github.com/LAJENUNESSE/my_server/pkgs/container/my-server)
[![License](https://img.shields.io/badge/license-MIT-green)](LICENSE)

一个现代化的、企业级的C++ HTTP服务器，具备完整的可观测性、依赖注入和云原生特性。

## ✨ 核心特性

### 🏗️ 企业级架构
- **依赖注入容器**：支持单例和工厂模式的服务管理
- **模块化设计**：清晰的分层架构，易于扩展和维护
- **RAII资源管理**：内存安全，无泄漏风险

### 📊 完整可观测性
- **Prometheus指标**：自动收集HTTP请求、连接数等关键指标
- **结构化日志**：JSON格式日志，支持trace ID关联
- **健康检查**：`/health` 和 `/ready` 端点，支持Kubernetes

### 🐳 云原生支持
- **Docker容器化**：多阶段构建，最小化镜像大小
- **CI/CD管道**：GitHub Actions自动化构建、测试、发布
- **多平台支持**：Linux AMD64/ARM64架构

## 📂 项目结构

项目经过重构，遵循清晰、自解释的目录结构：

- **`/src`**: 核心源代码，包含所有生产环境的C++业务逻辑。
- **`/www`**: 前端文件，包括HTML, CSS, 和 JavaScript。
  - **`/www/diagnostic-tools.html`**: **唯一的**前端诊断和测试入口。
- **`/tests`**: 后端 GTest 单元测试和集成测试。
- **`/examples`**: 可独立编译和运行的C++代码示例，用于演示特定功能。
- **`/docs`**: 项目文档。
  - **`/docs/archive`**: 存放过时或历史性的报告和文档。
- **`CMakeLists.txt`**: 项目的主构建文件。

## 🚀 快速开始

### 前置要求
- C++20 兼容编译器 (GCC 10+, Clang 12+)
- CMake 3.20+
- vcpkg 包管理器

### 本地开发

```bash
# 克隆项目
git clone https://github.com/LAJENUNESSE/my_server.git
cd my_server

# 安装依赖
vcpkg install

# 构建项目
mkdir build && cd build
cmake .. -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake
make -j$(nproc)

# 运行测试
./my_server_tests

# 启动服务器（推荐从仓库根目录运行）
cd .. && ./build/my_server_app

# 也可在 build/ 目录运行（已自动探测静态目录）
# cd build && ./my_server_app

# 如需覆盖静态目录
# WEB_ROOT=/absolute/path/to/www ./build/my_server_app
```

### Docker 部署

```bash
# 构建镜像
docker build -t my-server:latest .

# 运行容器
docker run -p 9999:9999 my-server:latest

# 或使用预构建镜像
docker run -p 9999:9999 ghcr.io/lajenunesse/my-server:latest
```

## 📖 API 文档

### 健康检查端点

#### GET /health
基础活性检查，用于负载均衡器监控。

```bash
curl http://localhost:9999/health
```

响应：
```json
{
  "status": "ok",
  "service": "my_server",
  "version": "2.0.0",
  "uptime_seconds": 3600,
  "timestamp": 1753259048240
}
```

#### GET /ready
深度就绪性检查，验证所有依赖服务状态。

```bash
curl http://localhost:9999/ready
```

响应：
```json
{
  "status": "ready",
  "service": "my_server",
  "version": "2.0.0",
  "timestamp": 1753259086731,
  "checks": [
    {
      "name": "MetricsService",
      "status": "ready",
      "message": "Metrics collection is operational"
    }
  ]
}
```

### 业务端点

#### GET /
主页端点，返回欢迎页面。

#### GET /hello
简单的问候端点。

#### POST /api/login
用户登录端点。

请求体：
```json
{
  "username": "admin",
  "password": "admin123"
}
```

### 监控端点

#### GET /metrics
Prometheus格式的指标数据。

```bash
curl http://localhost:9999/metrics
```

## 🏗️ 架构设计

### 依赖注入系统
```cpp
// 服务注册
auto container = std::make_shared<ServiceContainer>();
container->registerSingleton<MetricsService>(metricsService);

// 服务使用
auto service = container->getService<MetricsService>();
```

### 结构化日志
```cpp
// 带上下文的日志
StructuredLogger::logWithFields(spdlog::level::info, 
    "HTTP request processed", 
    nlohmann::json{
        {"method", "GET"},
        {"path", "/api/users"},
        {"status_code", 200},
        {"duration_ms", 15.3}
    });
```

### 指标收集
```cpp
// 自动指标收集
auto middleware = std::make_shared<HttpMetricsMiddleware>(metricsService);
router.addRoute(HttpRequest::kGet, "/api/data", 
    middleware->wrapHandler(dataHandler));
```

## 🧪 测试与诊断

本项目的测试策略已经过简化和统一。

### 后端单元/集成测试
所有后端的C++测试都已整合到 **`my_server_tests`** 可执行文件中，使用Google Test框架。

```bash
# 1. 构建项目
mkdir -p build && cd build
cmake ..
make

# 2. 运行所有测试
./my_server_tests

# 3. 运行特定测试套件 (例如，所有与Metrics相关的测试)
./my_server_tests --gtest_filter="*Metrics*"
```
该测试套件包含单元测试以及需要实时服务器运行的集成测试（例如HTTP端点检查）。

### 前端与连接诊断
所有前端功能、服务器连接和数据模拟测试都集中在 **`diagnostic-tools.html`** 页面。

- **访问方式**: 启动 `my_server_app` 后，在浏览器中打开 `http://localhost:9999/diagnostic-tools.html`。
- **功能**:
  - 测试HTTP和WebSocket连接。
  - 检查健康端点 (`/health`, `/ready`)。
  - 向仪表盘 **`dashboard.html`** 发送模拟数据，以验证前端UI。

## 📊 监控和运维

### 日志查看
```bash
# 结构化日志输出
docker logs my-server-container | jq '.'

# 按trace ID过滤
docker logs my-server-container | jq 'select(.trace_id == "20250723-114707-abcd1234")'
```

### 指标监控
集成Prometheus和Grafana进行监控：

```yaml
# prometheus.yml
scrape_configs:
  - job_name: 'my-server'
    static_configs:
      - targets: ['localhost:9999']
```

## 🤝 贡献指南

1. Fork 本项目
2. 创建特性分支 (`git checkout -b feature/amazing-feature`)
3. 提交变更 (`git commit -m 'Add amazing feature'`)
4. 推送到分支 (`git push origin feature/amazing-feature`)
5. 创建 Pull Request

### 开发规范
- 遵循 [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/)
- 所有公共API必须有单元测试
- 提交信息使用 [Conventional Commits](https://www.conventionalcommits.org/)

## 📝 许可证

本项目采用 MIT 许可证。详情请查看 [LICENSE](LICENSE) 文件。

## 🔗 相关链接

- [GitHub Actions](https://github.com/LAJENUNESSE/my_server/actions)
- [Docker Images](https://github.com/LAJENUNESSE/my_server/pkgs/container/my-server)
- [Issues](https://github.com/LAJENUNESSE/my_server/issues)
- [Pull Requests](https://github.com/LAJENUNESSE/my_server/pulls)
