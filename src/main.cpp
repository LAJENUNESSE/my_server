#include "net/TcpServer.h"
#include "net/EventLoop.h"
#include "net/InetAddress.h"
#include "net/HttpRouter.h"
#include "net/TcpConnection.h"
#include "net/HttpRequest.h"
#include "net/HttpResponse.h"
#include "net/WebSocketManager.h"
#include "base/Config.h"
#include "base/ServiceContainer.h"
#include "base/ApplicationService.h"
#include "base/UserAuthService.h"
#include "base/MetricsService.h"
#include "base/HealthCheckService.h"
#include "base/DatabaseService.h"
#include "base/CacheService.h"
#include "base/SecurityService.h"
#include "base/SecurityMiddleware.h"
#include "base/ChatWebSocketHandler.h"
#include "base/StructuredLogger.h"
#include "base/TraceContext.h"
#include "base/PerformanceManager.h"
#include "base/MetricsPublisher.h"
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"
#include <string>
#include <functional>
#include <memory>
#include <fstream>
#include <vector>
#include <filesystem>
#include <cstdlib>

// =================================================================
// Service Setup and Initialization
// =================================================================

/**
 * @brief 初始化依赖注入容器和所有服务
 * @return 配置好的服务容器
 */
std::shared_ptr<base::ServiceContainer> setupServices() {
    auto container = std::make_shared<base::ServiceContainer>();
    
    // 注册指标服务
    auto metricsService = std::make_shared<base::MetricsService>();
    container->registerSingleton<base::MetricsService>(metricsService);
    
    // 初始化数据库服务（如果配置了数据库）
    std::shared_ptr<base::IDatabaseService> databaseService;
    
    LOG_DEBUG_JSON("About to initialize database service", {
        {"component", "ServiceContainer"}
    });
    
    try {
        auto dbConfig = Config::instance().getDatabaseConfig();
        if (!dbConfig.empty() && !dbConfig["host"].get<std::string>().empty()) {
            LOG_DEBUG_JSON("Found database config, initializing DatabaseService", {
                {"host", dbConfig["host"]},
                {"component", "ServiceContainer"}
            });
            
            databaseService = std::make_shared<base::DatabaseService>(Config::instance());
            container->registerSingleton<base::IDatabaseService>(databaseService);
            
            LOG_INFO_JSON("Database service initialized", {
                {"host", dbConfig["host"]},
                {"database", dbConfig["name"]},
                {"component", "ServiceContainer"}
            });
        } else {
            LOG_DEBUG_JSON("No database config found, skipping database service", {
                {"component", "ServiceContainer"}
            });
        }
    } catch (const std::exception& e) {
        LOG_WARN_JSON("Database service initialization failed, using mock data", {
            {"error", e.what()},
            {"component", "ServiceContainer"}
        });
    }
    
    // 初始化缓存服务（优先Redis，失败时使用内存缓存）
    std::shared_ptr<base::ICacheService> cacheService;
    try {
        auto redisConfig = Config::instance().getRedisConfig();
        if (!redisConfig.empty() && !redisConfig["host"].get<std::string>().empty()) {
            cacheService = std::make_shared<base::RedisCacheService>(Config::instance());
            LOG_INFO_JSON("Redis cache service initialized", {
                {"host", redisConfig["host"]},
                {"port", redisConfig["port"]},
                {"component", "ServiceContainer"}
            });
        } else {
            throw std::runtime_error("Redis config not found, using memory cache");
        }
    } catch (const std::exception& e) {
        LOG_WARN_JSON("Redis cache initialization failed, using memory cache", {
            {"error", e.what()},
            {"component", "ServiceContainer"}
        });
        cacheService = std::make_shared<base::MemoryCacheService>();
    }
    container->registerSingleton<base::ICacheService>(cacheService);
    
    // 注册用户认证服务（根据是否有数据库服务选择实现）
    std::shared_ptr<base::IUserAuthService> userAuthService;
    if (databaseService && cacheService) {
        auto enhancedAuth = std::make_shared<base::EnhancedUserAuthService>(databaseService, cacheService);
        
        // 初始化数据库表结构
        try {
            enhancedAuth->initializeDatabase();
            userAuthService = enhancedAuth;
            LOG_INFO_JSON("Enhanced user auth service initialized with database support", {
                {"component", "ServiceContainer"}
            });
        } catch (const std::exception& e) {
            LOG_WARN_JSON("Enhanced auth service initialization failed, falling back to simple auth", {
                {"error", e.what()},
                {"component", "ServiceContainer"}
            });
            userAuthService = std::make_shared<base::SimpleUserAuthService>();
        }
    } else {
        userAuthService = std::make_shared<base::SimpleUserAuthService>();
        LOG_INFO_JSON("Simple user auth service initialized", {
            {"component", "ServiceContainer"}
        });
    }
    container->registerSingleton<base::IUserAuthService>(userAuthService);
    
    // 注册安全服务（Phase 5新增）
    std::string jwtSecret = "my-super-secret-jwt-key-for-development"; // 在生产环境中应该从配置文件或环境变量读取
    auto securityService = std::make_shared<base::SecurityService>(jwtSecret);
    container->registerSingleton<base::SecurityService>(securityService);
    
    // 注册安全中间件（Phase 5新增）
    auto securityMiddleware = std::make_shared<base::SecurityMiddleware>(securityService);
    container->registerSingleton<base::SecurityMiddleware>(securityMiddleware);
    
    LOG_INFO_JSON("Security services initialized", {
        {"jwt_enabled", true},
        {"api_key_management", true},
        {"rbac_enabled", true},
        {"component", "ServiceContainer"}
    });

    // 注册健康检查服务
    auto healthCheckService = std::make_shared<base::HealthCheckService>(container);
    container->registerSingleton<base::HealthCheckService>(healthCheckService);
    
    // 注册应用服务
    auto appService = std::make_shared<base::ApplicationService>(container);
    container->registerSingleton<base::ApplicationService>(appService);
    
    // 注册性能管理器（Phase 6.4新增）
    auto performanceManager = std::make_shared<PerformanceManager>();
    container->registerSingleton<PerformanceManager>(performanceManager);
    
    // Phase 7: 实时监控仪表盘组件
    // 如果配置中启用了仪表盘功能
    bool dashboardEnabled = true; // 默认启用，可以从配置文件读取
    if (dashboardEnabled && cacheService) {
        // 创建并启动指标发布器
        auto metricsPublisher = std::make_shared<base::MetricsPublisher>(
            metricsService, cacheService);
        metricsPublisher->startPublishing(1000); // 每秒发布一次
        container->registerSingleton<base::MetricsPublisher>(metricsPublisher);
        
        LOG_INFO_JSON("Phase 7 MetricsPublisher initialized", {
            {"component", "MetricsPublisher"},
            {"publish_interval_ms", 1000}
        });
    }
    
    // 初始化WebSocket管理器和聊天服务
    auto webSocketManager = std::make_shared<net::WebSocketManager>();
    container->registerSingleton<net::WebSocketManager>(webSocketManager);
    
    // 初始化聊天WebSocket处理器
    auto chatHandler = std::make_shared<chat::ChatWebSocketHandler>();
    chatHandler->setWebSocketManager(webSocketManager);
    chatHandler->setSecurityService(securityService);
    if (chatHandler->initialize()) {
        webSocketManager->setDefaultCallbacks(chatHandler->getCallbacks());
        container->registerSingleton<chat::ChatWebSocketHandler>(chatHandler);
        
        LOG_INFO_JSON("Chat WebSocket service initialized", {
            {"component", "ChatWebSocketHandler"},
            {"websocket_endpoint", "/ws"}
        });
    } else {
        LOG_ERROR_JSON("Failed to initialize Chat WebSocket service", {
            {"component", "ChatWebSocketHandler"}
        });
    }
    
    LOG_INFO_JSON("Service container initialized with WebSocket chat support", {
        {"services_registered", 10},
        {"services", {"MetricsService", "DatabaseService", "CacheService", "UserAuthService", "SecurityService", "SecurityMiddleware", "HealthCheckService", "ApplicationService", "PerformanceManager", "WebSocketManager", "ChatWebSocketHandler"}},
        {"database_enabled", databaseService != nullptr},
        {"cache_type", databaseService ? "redis_or_memory" : "memory"},
        {"auth_type", databaseService ? "enhanced" : "simple"},
        {"security_enabled", true},
        {"jwt_authentication", true},
        {"websocket_chat_enabled", true},
        {"component", "ServiceContainer"}
    });
    return container;
}

// =================================================================
// Network Callbacks
// =================================================================

/**
 * @brief 适配器函数：将SecurityMiddleware的HttpHandler转换为HttpMetricsMiddleware兼容的格式
 * @param securityHandler SecurityMiddleware的处理函数
 * @return 转换后的处理函数
 */
std::function<void(const HttpRequest&, HttpResponse*)> 
adaptSecurityHandler(std::function<void(const HttpRequest&, HttpResponse&)> securityHandler) {
    return [securityHandler](const HttpRequest& req, HttpResponse* resp) {
        securityHandler(req, *resp);
    };
}

/**
 * @brief 组合中间件：压缩 + 指标监控
 * @param compressionMiddleware 压缩中间件
 * @param metricsMiddleware 指标中间件
 * @param handler 原始处理函数
 * @return 组合后的处理函数
 */
std::function<void(const HttpRequest&, HttpResponse*)>
wrapWithCompressionAndMetrics(
    std::shared_ptr<net::HttpCompressionMiddleware> compressionMiddleware,
    std::shared_ptr<base::HttpMetricsMiddleware> metricsMiddleware,
    std::function<void(const HttpRequest&, HttpResponse*)> handler
) {
    // 先应用压缩中间件，再应用指标中间件
    auto compressedHandler = compressionMiddleware->wrapHandler(handler);
    return metricsMiddleware->wrapHandler(compressedHandler);
}

/**
 * @brief 组合安全中间件：安全 + 压缩 + 指标监控
 * @param compressionMiddleware 压缩中间件
 * @param metricsMiddleware 指标中间件
 * @param securityHandler 安全处理函数
 * @return 组合后的处理函数
 */
std::function<void(const HttpRequest&, HttpResponse*)>
wrapSecurityWithCompressionAndMetrics(
    std::shared_ptr<net::HttpCompressionMiddleware> compressionMiddleware,
    std::shared_ptr<base::HttpMetricsMiddleware> metricsMiddleware,
    std::function<void(const HttpRequest&, HttpResponse&)> securityHandler
) {
    // 先转换安全处理函数格式，再应用压缩和指标中间件
    auto adaptedHandler = adaptSecurityHandler(securityHandler);
    return wrapWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware, adaptedHandler);
}

/**
 * @brief 创建带有指标记录功能的连接回调
 * @param metricsService 指标服务
 * @return 连接回调函数
 */
std::function<void(const std::shared_ptr<TcpConnection>&)> 
createConnectionCallback(std::shared_ptr<base::MetricsService> metricsService) {
    return [metricsService](const std::shared_ptr<TcpConnection>& conn) {
        if (conn->connected()) {
            LOG_INFO_JSON("New connection established", {
                {"type", "connection_event"},
                {"event", "connection_up"},
                {"peer_address", conn->peerAddress().toIpPort()},
                {"component", "TcpServer"}
            });
            metricsService->recordConnection();
        } else {
            LOG_INFO_JSON("Connection closed", {
                {"type", "connection_event"},
                {"event", "connection_down"},
                {"peer_address", conn->peerAddress().toIpPort()},
                {"component", "TcpServer"}
            });
            metricsService->recordDisconnection();
        }
    };
}

// =================================================================
// Route Setup
// =================================================================

// MIME 类型映射
std::string getMimeType(const std::string& path) {
    if (path.ends_with(".html")) return "text/html; charset=utf-8";
    if (path.ends_with(".css")) return "text/css";
    if (path.ends_with(".js")) return "application/javascript";
    if (path.ends_with(".png")) return "image/png";
    if (path.ends_with(".jpg")) return "image/jpeg";
    if (path.ends_with(".svg")) return "image/svg+xml";
    return "application/octet-stream";
}

// 静态文件服务处理器
void serveStaticFile(const std::string& webRoot, const HttpRequest& req, HttpResponse* resp) {
    std::string path = req.path();
    if (path == "/") {
        path = "/index.html";
    }

    std::string fullPath = webRoot + path;

    // 安全检查，防止目录遍历
    if (fullPath.find("..") != std::string::npos) {
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setBody("400 Bad Request: Directory traversal attempt detected.");
        return;
    }

    std::ifstream file(fullPath, std::ios::in | std::ios::binary);
    if (file) {
        std::ostringstream contents;
        contents << file.rdbuf();
        file.close();

        resp->setStatusCode(HttpResponse::k200Ok);
        resp->setContentType(getMimeType(fullPath));
        resp->setBody(contents.str());
    } else {
        resp->setStatusCode(HttpResponse::k404NotFound);
        resp->setBody("404 Not Found");
    }
}


// 自动探测静态资源根目录
static std::string determineWebRoot(const Config& config) {
    namespace fs = std::filesystem;

    auto isValidDir = [](const fs::path& dir) -> bool {
        std::error_code ec;
        if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) return false;
        // 允许没有 index.html 的目录，但更偏好包含 index.html
        return true;
    };

    auto hasIndex = [](const fs::path& dir) -> bool {
        std::error_code ec;
        return fs::exists(dir / "index.html", ec);
    };

    std::vector<fs::path> candidates;

    // 1) 环境变量覆盖
    if (const char* env = std::getenv("WEB_ROOT"); env && *env) {
        candidates.emplace_back(fs::path(env));
    }

    // 2) 配置项 web_root
    std::string cfgRoot = config.getWebRoot();
    if (!cfgRoot.empty()) {
        fs::path p(cfgRoot);
        // 按照相对/绝对两种情况加入候选
        if (p.is_absolute()) {
            candidates.emplace_back(p);
        } else {
            // 相对当前工作目录
            candidates.emplace_back(fs::current_path() / p);
        }
    }

    // 3) cwd/www
    candidates.emplace_back(fs::current_path() / "www");

    // 4) <可执行文件目录>/../www
    try {
        fs::path exe = fs::canonical("/proc/self/exe");
        fs::path exeDir = exe.parent_path();
        candidates.emplace_back(exeDir.parent_path() / "www");
    } catch (...) {
        // 忽略异常，继续使用其他候选项
    }

    // 去重（保留顺序）
    std::vector<fs::path> unique;
    for (const auto& c : candidates) {
        bool dup = false;
        for (const auto& u : unique) {
            if (fs::weakly_canonical(c) == fs::weakly_canonical(u)) { dup = true; break; }
        }
        if (!dup) unique.push_back(c);
    }

    // 优先选择存在且包含 index.html 的目录
    for (const auto& d : unique) {
        if (isValidDir(d) && hasIndex(d)) {
            spdlog::info("Using web root: {}", d.string());
            return d.string();
        }
    }
    // 次优选择存在的目录
    for (const auto& d : unique) {
        if (isValidDir(d)) {
            spdlog::warn("Using web root without index.html: {}", d.string());
            return d.string();
        }
    }
    // 最后 fallback 到配置值或默认值（不检查存在性）
    spdlog::warn("No valid web root found, falling back to: {}", cfgRoot.empty() ? std::string("www") : cfgRoot);
    return cfgRoot.empty() ? std::string("www") : cfgRoot;
}


/**
 * @brief 配置HTTP路由
 * @param router HTTP路由器
 * @param appService 应用服务实例
 * @param serviceContainer 服务容器
 */
void setupRoutes(HttpRouter& router, 
                std::shared_ptr<base::ApplicationService> appService,
                std::shared_ptr<base::ServiceContainer> serviceContainer) {
    auto metricsMiddleware = appService->getMetricsMiddleware();
    auto compressionMiddleware = appService->getCompressionMiddleware();
    auto healthCheckService = serviceContainer->getService<base::HealthCheckService>();
    auto securityMiddleware = serviceContainer->getService<base::SecurityMiddleware>();
    auto webSocketManager = serviceContainer->getService<net::WebSocketManager>();
    
    // WebSocket路由（必须在其他路由之前添加，因为它是特殊的升级连接）
    router.addRoute(HttpRequest::kGet, "/ws", 
        [webSocketManager](const HttpRequest& req, HttpResponse* resp) {
            // 检查是否为WebSocket升级请求
            if (req.getHeader("Connection").find("Upgrade") != std::string::npos &&
                req.getHeader("Upgrade") == "websocket") {
                
                LOG_INFO_JSON("WebSocket upgrade request received", {
                    {"component", "WebSocketManager"},
                    {"path", req.path()},
                    {"user_agent", req.getHeader("User-Agent")},
                    {"ws_key", req.getHeader("Sec-WebSocket-Key")}
                });
                
                // 使用WebSocketManager执行握手
                // 注意：这里我们需要TcpConnection，但在HTTP handler中可能不直接可用
                // 暂时设置基本的升级响应，实际的握手将在更低层处理
                if (webSocketManager->performHandshake(req, resp, nullptr)) {
                    LOG_INFO_JSON("WebSocket handshake successful", {
                        {"component", "WebSocketManager"},
                        {"path", req.path()}
                    });
                } else {
                    LOG_ERROR_JSON("WebSocket handshake failed", {
                        {"component", "WebSocketManager"},
                        {"path", req.path()}
                    });
                    resp->setStatusCode(HttpResponse::k400BadRequest);
                    resp->setBody("WebSocket handshake failed");
                }
            } else {
                // 不是WebSocket升级请求，返回错误
                resp->setStatusCode(HttpResponse::k400BadRequest);
                resp->setBody("Bad Request - Expected WebSocket upgrade");
                LOG_WARN_JSON("Invalid WebSocket upgrade request", {
                    {"component", "WebSocketManager"},
                    {"path", req.path()},
                    {"reason", "invalid_upgrade_headers"}
                });
            }
        });
    
    // 健康检查端点
    router.addRoute(HttpRequest::kGet, "/health", 
        [healthCheckService](const HttpRequest& req, HttpResponse* resp) {
            healthCheckService->handleHealthCheck(req, resp);
        });
    
    router.addRoute(HttpRequest::kGet, "/ready", 
        [healthCheckService](const HttpRequest& req, HttpResponse* resp) {
            healthCheckService->handleReadinessCheck(req, resp);
        });
    
    // API 端点
    router.addRoute(HttpRequest::kPost, "/api/login", 
        wrapWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            [appService](const HttpRequest& req, HttpResponse* resp) {
                appService->handleLogin(req, resp);
            }));

    router.addRoute(HttpRequest::kGet, "/metrics", 
        [appService](const HttpRequest& req, HttpResponse* resp) {
            appService->handleMetrics(req, resp);
        });

    // 安全 API 端点
    router.addRoute(HttpRequest::kPost, "/api/auth/login",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createLoginHandler()));

    router.addRoute(HttpRequest::kPost, "/api/auth/logout",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createLogoutHandler()));

    router.addRoute(HttpRequest::kPost, "/api/auth/refresh",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createRefreshHandler()));

    router.addRoute(HttpRequest::kPost, "/api/auth/api-keys",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createApiKeyGenerateHandler()));

    router.addRoute(HttpRequest::kGet, "/api/auth/api-keys",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createApiKeyListHandler()));

    router.addRoute(HttpRequest::kDelete, "/api/auth/api-keys",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createApiKeyRevokeHandler()));

    router.addRoute(HttpRequest::kGet, "/api/protected/profile",
        wrapWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            adaptSecurityHandler(
                securityMiddleware->wrapHandlerWithRole(
                    [](const HttpRequest& req, HttpResponse& resp) {
                        nlohmann::json response = {
                            {"status", "success"},
                            {"message", "这是一个受保护的端点"},
                            {"user_info", "从JWT令牌中提取的用户信息"},
                            {"timestamp", std::time(nullptr)}
                        };
                        resp.setStatusCode(HttpResponse::k200Ok);
                        resp.addHeader("Content-Type", "application/json");
                        resp.setBody(response.dump());
                    },
                    base::UserRole::User
                )
            )
        ));

    router.addRoute(HttpRequest::kGet, "/api/admin/stats",
        wrapWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            adaptSecurityHandler(
                securityMiddleware->wrapHandlerWithRole(
                    [](const HttpRequest& req, HttpResponse& resp) {
                        nlohmann::json response = {
                            {"status", "success"},
                            {"message", "管理员统计信息"},
                            {"stats", {
                                {"total_users", 100},
                                {"active_sessions", 25},
                                {"api_calls_today", 5000}
                            }},
                            {"timestamp", std::time(nullptr)}
                        };
                        resp.setStatusCode(HttpResponse::k200Ok);
                        resp.addHeader("Content-Type", "application/json");
                        resp.setBody(response.dump());
                    },
                    base::UserRole::Admin
                )
            )
        ));

    // 静态文件通配符路由 (必须在所有其他精确路由之后)
    // 选择静态目录（支持环境变量/配置/自动探测）
    const std::string webRoot = determineWebRoot(Config::instance());

    router.setWildcardHandler(
        wrapWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            [webRoot](const HttpRequest& req, HttpResponse* resp) {
                serveStaticFile(webRoot, req, resp);
            }
        )
    );
    
    // =================================================================
    // Phase 5: Security API Endpoints (JWT Authentication)
    // =================================================================
    
    // JWT登录端点 (POST /api/auth/login)
    router.addRoute(HttpRequest::kPost, "/api/auth/login", 
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware, 
            securityMiddleware->createLoginHandler()));
    
    // JWT登出端点 (POST /api/auth/logout)  
    router.addRoute(HttpRequest::kPost, "/api/auth/logout",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createLogoutHandler()));
    
    // JWT刷新端点 (POST /api/auth/refresh)
    router.addRoute(HttpRequest::kPost, "/api/auth/refresh",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createRefreshHandler()));
    
    // API密钥管理端点 (需要管理员权限)
    router.addRoute(HttpRequest::kPost, "/api/auth/api-keys",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createApiKeyGenerateHandler()));
    
    router.addRoute(HttpRequest::kGet, "/api/auth/api-keys", 
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createApiKeyListHandler()));
    
    router.addRoute(HttpRequest::kDelete, "/api/auth/api-keys",
        wrapSecurityWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            securityMiddleware->createApiKeyRevokeHandler()));
    
    // 受保护的示例端点 (需要用户权限)
    router.addRoute(HttpRequest::kGet, "/api/protected/profile",
        wrapWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            adaptSecurityHandler(
                securityMiddleware->wrapHandlerWithRole(
                    [](const HttpRequest& req, HttpResponse& resp) {
                        nlohmann::json response = {
                            {"status", "success"},
                            {"message", "这是一个受保护的端点"},
                            {"user_info", "从JWT令牌中提取的用户信息"},
                            {"timestamp", std::time(nullptr)}
                        };
                        resp.setStatusCode(HttpResponse::k200Ok);
                        resp.addHeader("Content-Type", "application/json");
                        resp.setBody(response.dump());
                    },
                    base::UserRole::User
                )
            )
        ));
    
    // 管理员专用端点 (需要管理员权限)
    router.addRoute(HttpRequest::kGet, "/api/admin/stats",
        wrapWithCompressionAndMetrics(compressionMiddleware, metricsMiddleware,
            adaptSecurityHandler(
                securityMiddleware->wrapHandlerWithRole(
                    [](const HttpRequest& req, HttpResponse& resp) {
                        nlohmann::json response = {
                            {"status", "success"},
                            {"message", "管理员统计信息"},
                            {"stats", {
                                {"total_users", 100},
                                {"active_sessions", 25},
                                {"api_calls_today", 5000}
                            }},
                            {"timestamp", std::time(nullptr)}
                        };
                        resp.setStatusCode(HttpResponse::k200Ok);
                        resp.addHeader("Content-Type", "application/json");
                        resp.setBody(response.dump());
                    },
                    base::UserRole::Admin
                )
            )
        ));

    LOG_INFO_JSON("HTTP routes configured successfully", {
        {"routes_count", 14},
        {"health_endpoints", {"/health", "/ready"}},
        {"business_endpoints", {"/", "/hello", "/api/login"}},
        {"monitoring_endpoints", {"/metrics"}},
        {"security_endpoints", {
            "/api/auth/login", "/api/auth/logout", "/api/auth/refresh",
            "/api/auth/api-keys", "/api/protected/profile", "/api/admin/stats"
        }},
        {"jwt_authentication_enabled", true},
        {"api_key_management_enabled", true},
        {"rbac_protection_enabled", true},
        {"metrics_middleware_enabled", true},
        {"component", "Router"}
    });
}

// =================================================================
// main function
// =================================================================

int main(int argc, char *argv[])
{
    const std::string configPath = "server.json";
    
    // 初始化结构化日志系统
    base::StructuredLogger::initialize(spdlog::level::debug, true, false);
    
    // 初始化配置
    Config::instance().load(configPath);
    
    // 获取配置常量引用
    const auto& config = Config::instance();
    
    LOG_INFO_JSON("Starting HTTP server with enhanced enterprise features and hot reload", {
        {"version", "2.0"},
        {"features", {"dependency_injection", "metrics", "structured_logging", "hot_reload"}},
        {"config_path", configPath},
        {"component", "Main"}
    });

    try {
        LOG_INFO_JSON("About to initialize service container", {
            {"component", "Main"}
        });
        
        // 初始化服务容器和所有服务
        auto serviceContainer = setupServices();
        
        LOG_INFO_JSON("Service container initialized successfully", {
            {"component", "Main"}
        });
        
        auto appService = serviceContainer->getService<base::ApplicationService>();
        
        LOG_INFO_JSON("ApplicationService retrieved successfully", {
            {"component", "Main"}
        });
        auto metricsService = serviceContainer->getService<base::MetricsService>();

        // 初始化热重载功能
        if (!appService->initialize(configPath)) {
            LOG_ERROR_JSON("Failed to initialize hot reload functionality");
            return 1;
        }
        
        // 启动配置监控
        appService->startConfigWatch();
        
        LOG_INFO_JSON("Hot reload functionality initialized", {
            {"config_path", configPath},
            {"status", "monitoring_started"},
            {"component", "Main"}
        });

        // 创建事件循环和网络组件
        EventLoop loop;
        InetAddress listenAddr(config.getPort());
        TcpServer server(&loop, listenAddr, "EnhancedHttpServer");

        // 初始化性能优化管理器（Phase 6.4新增）
        auto performanceManager = serviceContainer->getService<PerformanceManager>();
        int threadCount = config.getThreadNum();
        int ioThreadCount = std::min(threadCount, 4); // I/O线程通常不需要太多
        int businessThreadCount = threadCount - ioThreadCount;
        
        if (performanceManager->initialize(ioThreadCount, businessThreadCount)) {
            LOG_INFO_JSON("Performance optimization initialized", {
                {"io_threads", ioThreadCount},
                {"business_threads", businessThreadCount},
                {"total_threads", threadCount},
                {"component", "PerformanceManager"}
            });
        }

        // 创建HTTP路由器并配置路由
        HttpRouter router;
        setupRoutes(router, appService, serviceContainer);

        // 设置服务器回调
        auto connectionCallback = createConnectionCallback(metricsService);
        server.setConnectionCallback(connectionCallback);
        server.setHttpCallback(std::bind(&HttpRouter::route, &router, 
                                       std::placeholders::_1, std::placeholders::_2));

        // 配置线程池并启动服务器
        server.setThreadNum(config.getThreadNum());
        
        LOG_INFO_JSON("Server configuration completed", {
            {"port", config.getPort()},
            {"thread_count", config.getThreadNum()},
            {"component", "TcpServer"}
        });
        
        server.start();
        
        LOG_INFO_JSON("HTTP server started successfully", {
            {"port", config.getPort()},
            {"status", "ready_to_accept_connections"},
            {"hot_reload_enabled", true},
            {"component", "TcpServer"}
        });
        
        loop.loop();
        
        // 程序退出时停止配置监控
        LOG_INFO_JSON("Shutting down server...", {
            {"component", "Main"}
        });
        appService->stopConfigWatch();
        
    } catch (const std::exception& e) {
        base::StructuredLogger::logError("Server startup failed", "Main", {
            {"error_type", "startup_failure"},
            {"exception_message", e.what()}
        });
        return 1;
    }

    return 0;
}
