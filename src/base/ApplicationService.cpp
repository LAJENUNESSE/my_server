#include "ApplicationService.h"
#include "spdlog/spdlog.h"
#include "nlohmann/json.hpp"

namespace base {

ApplicationService::ApplicationService(std::shared_ptr<ServiceContainer> container) 
    : container_(container) {
    initializeServices();
}

void ApplicationService::initializeServices() {
    try {
        userAuthService_ = container_->getService<IUserAuthService>();
        metricsService_ = container_->getService<MetricsService>();
        
        // 创建指标中间件
        metricsMiddleware_ = std::make_shared<HttpMetricsMiddleware>(metricsService_);
        
        spdlog::debug("ApplicationService initialized with required services");
    } catch (const std::exception& e) {
        spdlog::error("Failed to initialize ApplicationService: {}", e.what());
        throw;
    }
}

void ApplicationService::handleLogin(const HttpRequest& req, HttpResponse* resp) {
    spdlog::debug("Processing login request");

    // 检查请求方法是否为 POST
    if (req.method() != HttpRequest::kPost) {
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setContentType("application/json");
        resp->setBody("{\"status\":\"error\", \"message\":\"Please use POST method.\"}");
        return;
    }

    // 检查 Content-Type 是否为 application/json
    if (req.getHeader("Content-Type") != "application/json") {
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
            resp->setStatusCode(HttpResponse::k400BadRequest);
            resp->setContentType("application/json");
            resp->setBody("{\"status\":\"error\", \"message\":\"Username and password are required.\"}");
            return;
        }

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

            resp->setStatusCode(HttpResponse::k200Ok);
            resp->setContentType("application/json");
            resp->setBody(response.dump());
        } else {
            resp->setStatusCode(HttpResponse::k401Unauthorized);
            resp->setContentType("application/json");
            resp->setBody("{\"status\":\"error\", \"message\":\"Invalid username or password\"}");
        }
    } catch (const nlohmann::json::parse_error& e) {
        spdlog::warn("JSON parse error in login request: {}", e.what());
        resp->setStatusCode(HttpResponse::k400BadRequest);
        resp->setContentType("application/json");
        resp->setBody("{\"status\":\"error\", \"message\":\"Invalid JSON format.\"}");
    } catch (const std::exception& e) {
        spdlog::error("Error processing login request: {}", e.what());
        resp->setStatusCode(HttpResponse::k500InternalError);
        resp->setContentType("application/json");
        resp->setBody("{\"status\":\"error\", \"message\":\"Internal server error\"}");
    }
}

void ApplicationService::handleHomepage(const HttpRequest& req, HttpResponse* resp) {
    spdlog::debug("Processing homepage request");
    
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setContentType("text/html; charset=utf-8");
    resp->setBody("<html><body><h1>Homepage</h1><p>Welcome to our enhanced server!</p></body></html>");
}

void ApplicationService::handleHello(const HttpRequest& req, HttpResponse* resp) {
    spdlog::debug("Processing hello request");
    
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setStatusMessage("OK");
    resp->setContentType("text/plain");
    resp->setBody("Hello, this is /hello path from ApplicationService.");
}

void ApplicationService::handleMetrics(const HttpRequest& req, HttpResponse* resp) {
    spdlog::debug("Processing metrics request");
    metricsMiddleware_->handleMetricsRequest(req, resp);
}

} // namespace base
