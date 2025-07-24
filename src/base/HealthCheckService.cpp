#include "HealthCheckService.h"
#include "StructuredLogger.h"
#include "ServiceContainer.h"
#include "MetricsService.h"
#include "DatabaseService.h"
#include "CacheService.h"
#include "nlohmann/json.hpp"
#include <chrono>
#include <iomanip>
#include <sstream>

namespace base {

HealthCheckService::HealthCheckService(std::shared_ptr<ServiceContainer> container)
    : container_(container)
    , startTime_(std::chrono::steady_clock::now()) {
    StructuredLogger::logWithFields(spdlog::level::debug, 
        "HealthCheckService initialized", 
        nlohmann::json{{"component", "HealthCheckService"}});
}

void HealthCheckService::handleHealthCheck(const HttpRequest& req, HttpResponse* resp) {
    auto now = std::chrono::steady_clock::now();
    auto uptime = std::chrono::duration_cast<std::chrono::seconds>(now - startTime_).count();
    
    nlohmann::json response;
    response["status"] = "ok";
    response["service"] = "my_server";
    response["version"] = "3.0.0";
    response["uptime_seconds"] = uptime;
    response["timestamp"] = std::time(nullptr);
    
    LOG_DEBUG_JSON("Health check requested", {
        {"uptime_seconds", uptime},
        {"component", "HealthCheckService"}
    });
    
    resp->setStatusCode(HttpResponse::k200Ok);
    resp->setContentType("application/json");
    resp->setBody(response.dump());
}

void HealthCheckService::handleReadinessCheck(const HttpRequest& req, HttpResponse* resp) {
    nlohmann::json response;
    response["status"] = "ready";
    response["service"] = "my_server";
    response["version"] = "3.0.0";
    response["timestamp"] = std::time(nullptr);
    
    // 检查各个服务的状态
    nlohmann::json services;
    
    // 检查指标服务
    try {
        auto metricsService = container_->getService<MetricsService>();
        services["metrics"] = {
            {"status", "operational"},
            {"type", "MetricsService"}
        };
    } catch (const std::exception& e) {
        services["metrics"] = {
            {"status", "error"},
            {"error", e.what()}
        };
    }
    
    // 检查数据库服务（如果可用）
    try {
        if (container_->hasService<IDatabaseService>()) {
            auto dbService = container_->getService<IDatabaseService>();
            services["database"] = dbService->getStatus();
        } else {
            services["database"] = {
                {"status", "not_configured"},
                {"type", "mock"}
            };
        }
    } catch (const std::exception& e) {
        services["database"] = {
            {"status", "error"},
            {"error", e.what()}
        };
    }
    
    // 检查缓存服务（如果可用）
    try {
        if (container_->hasService<ICacheService>()) {
            auto cacheService = container_->getService<ICacheService>();
            services["cache"] = cacheService->getStatus();
        } else {
            services["cache"] = {
                {"status", "not_configured"},
                {"type", "none"}
            };
        }
    } catch (const std::exception& e) {
        services["cache"] = {
            {"status", "error"},
            {"error", e.what()}
        };
    }
    
    response["services"] = services;
    
    // 计算整体就绪状态
    bool allReady = true;
    for (const auto& [serviceName, serviceStatus] : services.items()) {
        if (serviceStatus.is_object() && serviceStatus.contains("status")) {
            std::string status = serviceStatus["status"];
            if (status == "error") {
                allReady = false;
                break;
            }
        }
    }
    
    if (allReady) {
        response["overall_status"] = "ready";
        resp->setStatusCode(HttpResponse::k200Ok);
    } else {
        response["overall_status"] = "not_ready";
        resp->setStatusCode(HttpResponse::k503ServiceUnavailable);
    }
    
    LOG_DEBUG_JSON("Readiness check completed", {
        {"overall_status", response["overall_status"]},
        {"services_count", services.size()},
        {"component", "HealthCheckService"}
    });
    
    resp->setContentType("application/json");
    resp->setBody(response.dump());
}

} // namespace base
