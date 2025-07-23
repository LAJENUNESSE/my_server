#pragma once

#include "net/HttpRequest.h"
#include "net/HttpResponse.h"
#include "base/ServiceContainer.h"
#include "base/StructuredLogger.h"
#include "base/MetricsService.h"
#include "base/UserAuthService.h"
#include "base/ApplicationService.h"
#include "nlohmann/json.hpp"
#include <chrono>

namespace base {

/**
 * HealthCheckService - 健康检查服务
 * 提供 /health 和 /ready 端点，用于监控和运维
 */
class HealthCheckService {
public:
    explicit HealthCheckService(std::shared_ptr<ServiceContainer> container)
        : container_(container)
        , startTime_(std::chrono::steady_clock::now()) {
        StructuredLogger::logWithFields(spdlog::level::debug, 
            "HealthCheckService initialized", 
            nlohmann::json{{"component", "HealthCheckService"}});
    }

    /**
     * 处理 /health 端点 - 基础活性检查
     * 这个端点应该总是返回200，除非服务完全无法响应
     */
    void handleHealthCheck(const HttpRequest& req, HttpResponse* resp) {
        auto uptime = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - startTime_).count();
        
        nlohmann::json response = {
            {"status", "ok"},
            {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count()},
            {"uptime_seconds", uptime},
            {"service", "my_server"},
            {"version", "2.0.0"}
        };
        
        resp->setStatusCode(HttpResponse::k200Ok);
        resp->setStatusMessage("OK");
        resp->setContentType("application/json");
        resp->setBody(response.dump());
        
        StructuredLogger::logWithFields(spdlog::level::debug,
            "Health check requested",
            nlohmann::json{
                {"component", "HealthCheckService"},
                {"endpoint", "/health"},
                {"uptime_seconds", uptime}
            });
    }

    /**
     * 处理 /ready 端点 - 就绪性检查
     * 检查所有核心服务是否已准备就绪
     */
    void handleReadinessCheck(const HttpRequest& req, HttpResponse* resp) {
        bool isReady = true;
        nlohmann::json checks = nlohmann::json::array();
        nlohmann::json summary = {
            {"status", "unknown"},
            {"timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count()},
            {"service", "my_server"},
            {"version", "2.0.0"}
        };

        // 检查核心服务是否可用
        try {
            // 检查 MetricsService
            auto metricsService = container_->getService<MetricsService>();
            checks.push_back({
                {"name", "MetricsService"},
                {"status", "ready"},
                {"message", "Metrics collection is operational"}
            });
        } catch (const std::exception& e) {
            isReady = false;
            checks.push_back({
                {"name", "MetricsService"},
                {"status", "not_ready"},
                {"message", e.what()}
            });
        }

        try {
            // 检查 UserAuthService
            auto authService = container_->getService<IUserAuthService>();
            checks.push_back({
                {"name", "UserAuthService"},
                {"status", "ready"},
                {"message", "Authentication service is operational"}
            });
        } catch (const std::exception& e) {
            isReady = false;
            checks.push_back({
                {"name", "UserAuthService"},
                {"status", "not_ready"},
                {"message", e.what()}
            });
        }

        try {
            // 检查 ApplicationService
            auto appService = container_->getService<ApplicationService>();
            checks.push_back({
                {"name", "ApplicationService"},
                {"status", "ready"},
                {"message", "Application service is operational"}
            });
        } catch (const std::exception& e) {
            isReady = false;
            checks.push_back({
                {"name", "ApplicationService"},
                {"status", "not_ready"},
                {"message", e.what()}
            });
        }

        // 设置总体状态
        summary["status"] = isReady ? "ready" : "not_ready";
        summary["checks"] = checks;

        // 设置HTTP响应
        if (isReady) {
            resp->setStatusCode(HttpResponse::k200Ok);
            resp->setStatusMessage("OK");
        } else {
            resp->setStatusCode(HttpResponse::k503ServiceUnavailable);
            resp->setStatusMessage("Service Unavailable");
        }
        
        resp->setContentType("application/json");
        resp->setBody(summary.dump());

        StructuredLogger::logWithFields(spdlog::level::info,
            "Readiness check completed",
            nlohmann::json{
                {"component", "HealthCheckService"},
                {"endpoint", "/ready"},
                {"overall_status", summary["status"]},
                {"services_checked", checks.size()}
            });
    }

private:
    std::shared_ptr<ServiceContainer> container_;
    std::chrono::steady_clock::time_point startTime_;
};

} // namespace base
