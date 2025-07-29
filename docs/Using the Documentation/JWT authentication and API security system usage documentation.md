## 🚀 企业级安全模块使用文档 (Phase 5)

本文档详细介绍了 `my_server` 项目中集成的企业级安全模块，该模块提供了基于 JWT 的身份验证、API 密钥管理、基于角色的访问控制（RBAC）以及其他关键安全功能。

### 核心功能

  * **JWT (JSON Web Token) 认证**：
      * **令牌签发**：用户登录成功后，系统会签发一个包含用户身份和权限信息的 JWT。
      * **令牌验证**：所有受保护的请求都需要在 `Authorization` 头中提供 `Bearer Token`。中间件会自动验证其有效性和签名。
      * **令牌刷新**：支持使用旧的有效令牌来获取新的令牌，以延长会话有效期。
  * **API 密钥管理**：
      * 为第三方系统或特殊应用场景生成、吊销和验证 API 密钥。
      * 密钥可以通过 `X-API-Key` 请求头或 `api_key` 查询参数进行传递。
  * **基于角色的访问控制 (RBAC)**：
      * 定义了从 `Guest` (访客) 到 `SuperAdmin` (超级管理员) 的多级用户角色。
      * 可以为每个 API 端点精细地配置所需的最低访问角色。
  * **端点权限管理**：
      * 可以集中配置每个 API 路径（Path）和方法（Method）的权限级别（公开、保护、管理员等）。
  * **安全中间件**：
      * 自动拦截和验证所有进入的请求，统一处理认证和授权逻辑，使业务代码与安全逻辑解耦。
  * **基础安全防护**：
      * 包含针对暴力破解的登录频率限制。

### 系统架构

该安全系统的核心由以下几个组件构成：

1.  **`SecurityMiddleware`**：作为请求的第一道关卡，它负责：

      * 从请求中提取 JWT 或 API 密钥。
      * 调用 `SecurityService` 进行验证。
      * 根据验证结果，决定是拒绝请求还是将其传递给业务处理函数。
      * 提供了一系列 Handler 用于快速创建安全相关的端点，如登录、登出等。

2.  **`SecurityService`**：安全逻辑的核心，负责：

      * 管理用户凭证验证、会话、API 密钥和端点权限。
      * 调用 `JwtUtils` 来生成和解析令牌。
      * 管理活跃的用户会话和 API 密钥信息。

3.  **`JwtUtils`**：一个独立的工具类，专门用于：

      * 创建、签名和验证符合 HS256 算法的 JWT。
      * 处理 Base64URL 编码和解码。

整个处理流程如下：
`请求` -\> `TcpServer` -\> `HttpRouter` -\> **`SecurityMiddleware`** -\> **`SecurityService`** -\> `业务 Handler`

### API 端点详解

所有安全相关的 API 都由 `main.cpp` 中的 `setupRoutes` 函数进行统一注册和包装。

#### 认证接口 (Authentication)

| 方法   | 路径                | 描述                                     | 权限    | 请求体 (Body)                                  | 成功响应 (200 OK)                                                              |
| :----- | :------------------ | :--------------------------------------- | :------ | :--------------------------------------------- | :----------------------------------------------------------------------------- |
| `POST` | `/api/auth/login`   | 用户登录，获取 JWT。             | 公开    | `{"username": "user", "password": "user123"}` | `{"status": "success", "token": "...", "message": "Login successful"}`         |
| `POST` | `/api/auth/logout`  | 用户登出，使当前会话失效。        | 已认证  | (无)                                           | `{"status": "success", "message": "Logout successful"}`                        |
| `POST` | `/api/auth/refresh` | 刷新 JWT，获取新令牌。        | 已认证  | (无)                                           | `{"status": "success", "token": "...", "message": "Token refreshed"}`          |

#### 受保护的业务接口

| 方法  | 路径                  | 描述                         | 权限        |
| :---- | :-------------------- | :--------------------------- | :---------- |
| `GET` | `/api/protected/profile` | 获取当前用户的个人资料。 | `User` (用户) |
| `GET` | `/api/admin/stats`    | 获取管理员统计信息。   | `Admin` (管理员) |

#### API 密钥管理接口

| 方法     | 路径                   | 描述                               | 权限           | 请求体 (Body)                                                              |
| :------- | :--------------------- | :--------------------------------- | :------------- | :------------------------------------------------------------------------- |
| `POST`   | `/api/auth/api-keys`   | 生成一个新的 API 密钥。     | `Admin` (管理员) | `{"name": "my-app", "expiration_days": 365, "endpoints": ["/api/data"]}` |
| `GET`    | `/api/auth/api-keys`   | 列出所有已生成的 API 密钥。 | `Admin` (管理员) | (无)                                                                       |
| `DELETE` | `/api/auth/api-keys`   | 吊销一个 API 密钥。         | `Admin` (管理员) | (无)                                                                       |

### 如何使用

#### 1\. 初始化

安全模块在 `main.cpp` 的 `setupServices` 函数中被自动初始化和注册到依赖注入容器中。

```cpp
// src/main.cpp

// 1. 定义JWT密钥（生产环境应从配置或环境变量读取）
std::string jwtSecret = "my-super-secret-jwt-key-for-development";

// 2. 创建并注册 SecurityService
auto securityService = std::make_shared<base::SecurityService>(jwtSecret);
container->registerSingleton<base::SecurityService>(securityService);

// 3. 创建并注册 SecurityMiddleware
auto securityMiddleware = std::make_shared<base::SecurityMiddleware>(securityService);
container->registerSingleton<base::SecurityMiddleware>(securityMiddleware);
```

#### 2\. 保护一个新的 API 端点

要为一个新的 API 端点添加安全保护，只需在 `setupRoutes` 中使用 `securityMiddleware` 进行包装即可。

**示例：添加一个需要管理员权限的新端点 `GET /api/admin/logs`**

```cpp
// src/main.cpp -> setupRoutes()

router.addRoute(HttpRequest::kGet, "/api/admin/logs",
    metricsMiddleware->wrapHandler(
        adaptSecurityHandler(
            securityMiddleware->wrapHandlerWithRole(
                // 你的业务逻辑 Handler
                [](const HttpRequest& req, HttpResponse& resp) {
                    nlohmann::json response = {
                        {"status", "success"},
                        {"logs", {"...log data..."}}
                    };
                    resp.setStatusCode(HttpResponse::k200Ok);
                    resp.addHeader("Content-Type", "application/json");
                    resp.setBody(response.dump());
                },
                // 指定需要的角色
                base::UserRole::Admin
            )
        )
    ));
```

#### 3\. 发起认证请求

  * **使用 JWT**：
    在请求头中添加 `Authorization` 字段。

    ```
    Authorization: Bearer <your_jwt_token>
    ```

  * **使用 API 密钥**：
    **方式一**：在请求头中添加 `X-API-Key` 字段。

    ```
    X-API-Key: <your_api_key>
    ```

    **方式二**：在 URL 查询参数中添加 `api_key`。

    ```
    GET /api/some/data?api_key=<your_api_key>
    ```

### 关键概念

  * **`UserRole`**：定义了用户的四种角色，权限级别从低到高：

    1.  `Guest`：未认证的访客。
    2.  `User`：普通认证用户。
    3.  `Admin`：管理员。
    4.  `SuperAdmin`：超级管理员。

  * **`PermissionLevel`**：定义了端点的四种权限级别：

    1.  `Public`：公开访问，无需任何认证。
    2.  `Protected`：需要认证（JWT 或 API 密钥均可）。
    3.  `Admin`：需要管理员或更高角色。
    4.  `SuperAdmin`：仅限超级管理员访问。

-----