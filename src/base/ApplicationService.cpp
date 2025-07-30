#include "ApplicationService.h"
#include "StructuredLogger.h"
#include "nlohmann/json.hpp"

namespace base {

ApplicationService::ApplicationService(std::shared_ptr<ServiceContainer> container) 
    : container_(container) {
    initializeServices();
}

bool ApplicationService::initialize(const std::string& configPath) {
    try {
        // 初始化热重载配置
        hotConfig_ = std::make_unique<HotReloadableConfig>(configPath);
        if (!hotConfig_->initialize()) {
            LOG_ERROR_JSON("Failed to initialize hot reloadable config");
            return false;
        }
        
        // 初始化配置监控服务
        configWatchService_ = std::make_unique<ConfigWatchService>(configPath);
        
        // 注册配置变更回调
        configWatchService_->onConfigChanged(
            [this](const ::Config& newConfig) {
                this->onConfigChanged(newConfig);
            }
        );
        
        LOG_INFO_JSON("ApplicationService hot reload initialized successfully");
        return true;
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to initialize ApplicationService hot reload", {
            {"exception_message", e.what()}
        });
        return false;
    }
}

void ApplicationService::startConfigWatch() {
    if (configWatchService_) {
        configWatchService_->start();
        LOG_INFO_JSON("Configuration hot reload started");
    }
}

void ApplicationService::stopConfigWatch() {
    if (configWatchService_) {
        configWatchService_->stop();
        LOG_INFO_JSON("Configuration hot reload stopped");
    }
}

void ApplicationService::initializeServices() {
    try {
        userAuthService_ = container_->getService<IUserAuthService>();
        metricsService_ = container_->getService<MetricsService>();
        
        // 初始化OpenTelemetry追踪管理器 (Phase 6.3新增)
        trace::OpenTelemetryManager::Config tracingConfig;
        tracingConfig.serviceName = "my_server";
        tracingConfig.serviceVersion = "3.0.0";
        tracingConfig.environment = "production";
        tracingConfig.exporterType = trace::OpenTelemetryManager::ExporterType::Console; // 开发环境使用控制台输出
        tracingConfig.enableBatching = true;
        
        tracingManager_ = std::make_shared<trace::OpenTelemetryManager>(tracingConfig);
        if (!tracingManager_->initialize()) {
            LOG_ERROR_JSON("Failed to initialize OpenTelemetry tracing manager");
            throw std::runtime_error("OpenTelemetry initialization failed");
        }
        
        // 创建增强追踪中间件，替换原有的指标中间件 (Phase 6.3新增)
        tracingMiddleware_ = std::make_shared<EnhancedHttpTracingMiddleware>(
            tracingManager_, metricsService_);
        
        // 保持指标中间件以便向后兼容
        metricsMiddleware_ = std::make_shared<HttpMetricsMiddleware>(metricsService_);
        
        // 创建压缩中间件 (Phase 6.2)
        compressionMiddleware_ = std::make_shared<net::HttpCompressionMiddleware>(
            6,      // 压缩级别 (1-9, 6为平衡性能和压缩比的推荐值)
            1024    // 最小压缩阈值 (小于1KB的响应不压缩)
        );
        
        LOG_DEBUG_JSON("ApplicationService initialized with OpenTelemetry tracing and Phase 6 enhancements");
    } catch (const std::exception& e) {
        base::StructuredLogger::logError("Failed to initialize ApplicationService", "ApplicationService", {
            {"error_type", "service_initialization_failed"},
            {"exception_message", e.what()}
        });
        throw;
    }
}

void ApplicationService::handleLogin(const HttpRequest& req, HttpResponse* resp) {
    LOG_DEBUG_JSON("Processing login request");

    // 检查请求方法是否为 POST
    if (req.method() != HttpRequest::kPost) {
        LOG_WARN_JSON("Login request with invalid method", {
            {"expected_method", "POST"},
            {"actual_method", req.method()},
            {"error_type", "invalid_http_method"}
        });
        
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setContentType("application/json");
        resp->setBody("{\"status\":\"error\", \"message\":\"Please use POST method.\"}");
        return;
    }

    // 检查 Content-Type 是否为 application/json
    if (req.getHeader("Content-Type") != "application/json") {
        LOG_WARN_JSON("Login request with invalid content type", {
            {"expected_content_type", "application/json"},
            {"actual_content_type", req.getHeader("Content-Type")},
            {"error_type", "invalid_content_type"}
        });
        
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setContentType("application/json");
        resp->setBody("{\"status\":\"error\", \"message\":\"Content-Type must be application/json.\"}");
        return;
    }

    try {
        // 解析 JSON
        auto jsonData = nlohmann::json::parse(req.body());
        std::string username = jsonData.value("username", "");
        std::string password = jsonData.value("password", "");

        if (username.empty() || password.empty()) {
            LOG_WARN_JSON("Login request with missing credentials", {
                {"username_provided", !username.empty()},
                {"password_provided", !password.empty()},
                {"error_type", "missing_credentials"}
            });
            
            resp->setStatusCode(HttpResponse::k400BadRequest);
            resp->setContentType("application/json");
            resp->setBody("{\"status\":\"error\", \"message\":\"Username and password are required.\"}");
            return;
        }

        LOG_INFO_JSON("Login attempt", {
            {"username", username},
            {"operation", "user_authentication"}
        });

        // 使用认证服务进行验证
        bool isAuthenticated = userAuthService_->authenticate(username, password);

        if (isAuthenticated) {
            // 获取用户信息
            std::string userInfo = userAuthService_->getUserInfo(username);
            
            nlohmann::json response;
            response["status"] = "ok";
            response["message"] = "Login successful!";
            if (!userInfo.empty()) {
                response["user"] = nlohmann::json::parse(userInfo);
            }

            LOG_INFO_JSON("Login successful", {
                {"username", username},
                {"operation", "user_authentication"},
                {"result", "success"}
            });

            resp->setStatusCode(HttpResponse::k200Ok);
            resp->setContentType("application/json");
            resp->setBody(response.dump());
        } else {
            LOG_WARN_JSON("Login failed", {
                {"username", username},
                {"operation", "user_authentication"},
                {"result", "failed"},
                {"reason", "invalid_credentials"}
            });
            
            resp->setStatusCode(HttpResponse::k401Unauthorized);
            resp->setContentType("application/json");
            resp->setBody("{\"status\":\"error\", \"message\":\"Invalid username or password\"}");
        }
    } catch (const nlohmann::json::parse_error& e) {
        base::StructuredLogger::logError("JSON parse error in login request", "ApplicationService", {
            {"error_type", "json_parse_error"},
            {"parse_error", e.what()},
            {"request_body_size", req.body().size()}
        });
        
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setContentType("application/json");
        resp->setBody("{\"status\":\"error\", \"message\":\"Invalid JSON format.\"}");
    } catch (const std::exception& e) {
        base::StructuredLogger::logError("Error processing login request", "ApplicationService", {
            {"error_type", "unexpected_error"},
            {"exception_message", e.what()}
        });
        
        resp->setStatusCode(HttpResponse::k500InternalError);
        resp->setContentType("application/json");
        resp->setBody("{\"status\":\"error\", \"message\":\"Internal server error\"}");
    }
}

void ApplicationService::handleHomepage(const HttpRequest& req, HttpResponse* resp) {
    LOG_DEBUG_JSON("Processing homepage request");
    
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setContentType("text/html; charset=utf-8");
    resp->setBody("<html><body><h1>Homepage</h1><p>Welcome to our enhanced server!</p></body></html>");
}

void ApplicationService::handleHello(const HttpRequest& req, HttpResponse* resp) {
    LOG_DEBUG_JSON("Processing hello request");
    
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setContentType("text/plain");
    resp->setBody("Hello, this is /hello path from ApplicationService.");
}

void ApplicationService::handleMetrics(const HttpRequest& req, HttpResponse* resp) {
    LOG_DEBUG_JSON("Processing metrics request");
    metricsMiddleware_->handleMetricsRequest(req, resp);
}

void ApplicationService::onConfigChanged(const ::Config& newConfig) {
    try {
        // 热重载配置到HotReloadableConfig
        if (hotConfig_ && hotConfig_->reloadConfig(newConfig)) {
            LOG_INFO_JSON("Configuration hot reloaded successfully", {
                {"action", "config_hot_reload"},
                {"component", "ApplicationService"}
            });
            
            // 通知服务容器配置已更新
            if (container_) {
                container_->onConfigurationChanged(newConfig);
            }
            
            // 可以在这里添加其他需要响应配置变更的逻辑
            // 例如：更新日志级别、重新初始化某些服务等
            
        } else {
            LOG_ERROR_JSON("Failed to reload configuration", {
                {"error_type", "config_reload_failed"},
                {"component", "ApplicationService"}
            });
        }
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Exception during configuration reload", {
            {"error_type", "config_reload_exception"},
            {"exception_message", e.what()},
            {"component", "ApplicationService"}
        });
    }
}

} // namespace base
