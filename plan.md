### **C++ 服务器企业级演进项目计划 (Roadmap)**

**总览:** 本计划旨在将现有 C++ 服务器项目从一个功能原型，逐步迭代升级为一个健壮、可扩展、功能丰富的企业级应用框架。计划分为三个主要阶段，外加一个贯穿始终的持续改进任务。

**项目管理建议:**

  * **版本控制:** 强烈建议为每个 `Phase` 或重要的 `Task` 创建新的 Git 分支，完成并通过测试后再合并回主干。
  * **迭代开发:** 不用追求一次性完成所有任务。按优先级完成每个小任务，每完成一个就进行测试，确保项目始终处于可用状态。
  * **测试驱动 (TDD):** 对于新功能，可以尝试先写测试用例，再写实现代码，这能极大地保证代码质量。

-----

#### **Phase 1: 基础强化与核心重构 (Foundation Hardening)**

**目标:** 提升现有代码的健壮性、可维护性和可测试性，为后续添加复杂功能打下坚实的基础。

| 任务 (Task) | 优先级 | 预计工作量 | 依赖 | 关键成果 (Key Result) |
| :--- | :---: | :---: | :--- | :--- |
| **1.1 扩展单元测试覆盖率** | **高** | M | - | 1. 为 `Buffer`, `HttpContext`, `HttpRouter` 等核心组件编写全面的单元测试。\<br\>2. 测试覆盖率达到一个基准线（如 70%）。 |
| **1.2 项目结构优化** | **中** | S | - | 1. 创建独立的 `http` 目录。\<br\>2. 将 `HttpRequest`, `HttpResponse`, `HttpContext`, `HttpRouter` 移动到新目录中，并更新 `CMakeLists.txt`。 |
| **1.3 增强错误处理与日志** | **高** | M | - | 1. 为关键系统调用失败（如 `accept`, `socket`）增加更详细的错误码日志。\<br\>2. 对可恢复的错误（如文件描述符耗尽）增加重试逻辑或警告。 |
| **1.4 增强 SSL/TLS 配置** | **低** | M | 任务 1.3 | 1. 允许从 `server.json` 配置文件中读取 SSL 证书路径、协议版本、加密套件等。\<br\>2. 封装一个更易用的 `SslContext` 配置类。 |
| **1.5 实现基础静态文件服务** | **高** | L | 任务 1.2 | 1. 在 `HttpRouter` 中添加一个 `serveStatic` 方法。\<br\>2. 能够根据请求 URI 返回 `www` 目录下的静态文件（HTML, CSS, JS, 图片等）。\<br\>3. 能够根据文件扩展名自动设置 `Content-Type`。 |

-----

#### **Phase 2: 功能扩展 - 现代化 Web 能力 (Feature Expansion)**

**目标:** 为服务器添加现代 Web 应用所需的关键功能，如 WebSocket 和更强大的业务逻辑处理能力。

| 任务 (Task) | 优先级 | 预计工作量 | 依赖 | 关键成果 (Key Result) |
| :--- | :---: | :---: | :--- | :--- |
| **2.1 引入业务逻辑线程池** | **高** | L | Phase 1 | 1. 在 `TcpServer` 中增加一个独立的 `ThreadPool` 用于处理耗时业务。\<br\>2. 修改 `handleLogin` 示例，将认证逻辑（模拟）提交到该线程池执行，完成后通过 `queueInLoop` 返回结果给 I/O 线程。\<br\>3. **确保 I/O 线程（EventLoop）绝不被阻塞**。 |
| **2.2 抽象服务层与依赖注入** | **中** | M | 任务 2.1 | 1. 创建 `UserService` 基类和实现。\<br\>2. `handleLogin` 不再直接包含业务逻辑，而是调用 `UserService` 的方法。\<br\>3. `TcpServer` 或 `HttpRouter` 负责创建并“注入”`UserService` 实例。 |
| **2.3 支持 WebSocket** | **高** | XL | Phase 1 | 1. `HttpContext` 能识别 `Upgrade: websocket` 请求头。\<br\>2. 实现 WebSocket 握手逻辑。\<br\>3. 实现 WebSocket 数据帧的解析器和封装器。\<br\>4. `TcpConnection` 能够“升级”为 WebSocket 模式，并提供 `onWsMessage`, `sendWsMessage` 等回调。 |
| **2.4 升级静态文件服务** | **低** | L | 任务 1.5 | 1. 增加对 `Cache-Control`, `ETag`, `Last-Modified` 等 HTTP 缓存头的支持。\<br\>2. 实现对 `sendfile` 系统调用的封装，提升大文件发送性能。 |

-----

#### **Phase 3: 企业级高级特性 (Enterprise-Grade Features)**

**目标:** 引入中间件、请求校验等高级设计，使之成为一个真正的应用“框架”，极大提升开发效率和项目的规范性。

| 任务 (Task) | 优先级 | 预计工作量 | 依赖 | 关键成果 (Key Result) |
| :--- | :---: | :---: | :--- | :--- |
| **3.1 实现中间件 (Middleware) 机制** | **高** | L | Phase 2 | 1. 重构 `HttpRouter`，让一个路由能绑定一个 `HttpCallback` 的 `std::vector`。\<br\>2. 请求到来时，按顺序执行回调链，每个回调函数可以选择调用 `next()` 或直接返回。\<br\>3. 实现一个 `Logger` 中间件作为示例。 |
| **3.2 开发通用请求校验中间件** | **中** | M | 任务 3.1 | 1. 创建一个 `RequestValidator` 中间件。\<br\>2. 能够根据配置，自动检查请求的 `Content-Type`、`Header` 是否存在、JSON Body 是否符合预定义的 Schema 等。 |
| **3.3 支持 Chunked 请求体与流式处理** | **低** | L | Phase 1 | 1. `HttpContext` 能够解析 `Transfer-Encoding: chunked` 的请求。\<br\>2. 为 `TcpConnection` 提供流式 Body 的处理回调，如 `onBodyChunk`，允许应用在接收大文件时分块处理。 |
| **3.4 实现优雅停机 (Graceful Shutdown)** | **中** | M | 任务 2.1 | 1. 捕获 `SIGINT` (Ctrl+C), `SIGTERM` 信号。\<br\>2. 收到信号后，首先停止 `Acceptor` 接受新连接，然后等待现有连接处理完毕或超时后，再安全退出 `EventLoop`。 |

-----

#### **贯穿始终的任务 (Ongoing Tasks)**

| 任务 (Task) | 描述 |
| :--- | :--- |
| **文档更新** | 每个新功能或重要修改都应该有对应的文档说明。可以是代码注释，也可以是独立的 `README.md` 或 `docs` 目录。 |
| **代码重构** | 在开发过程中，持续审视和重构现有代码，保持其清晰和高效。 |
| **性能基准测试** | 在完成重要性能相关任务（如业务线程池、sendfile）后，编写基准测试，量化性能提升。 |
