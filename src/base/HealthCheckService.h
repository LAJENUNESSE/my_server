#pragma once

#include "ServiceContainer.h"
#include "../net/HttpRequest.h"
#include "../net/HttpResponse.h"
#include <memory>
#include <chrono>

namespace base {

/**
 * HealthCheckService - 健康检查服务
 * 提供 /health 和 /ready 端点，用于监控和运维
 */
class HealthCheckService {
public:
    explicit HealthCheckService(std::shared_ptr<ServiceContainer> container);

    /**
     * 处理 /health 端点 - 基础活性检查
     * 这个端点应该总是返回200，除非服务完全无法响应
     */
    void handleHealthCheck(const HttpRequest& req, HttpResponse* resp);

    /**
     * 处理 /ready 端点 - 就绪性检查
     * 检查所有核心服务是否已准备就绪
     */
    void handleReadinessCheck(const HttpRequest& req, HttpResponse* resp);

private:
    std::shared_ptr<ServiceContainer> container_;
    std::chrono::steady_clock::time_point startTime_;
};

} // namespace base
