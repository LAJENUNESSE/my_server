#pragma once

#include "MetricsService.h"
#include "TraceContext.h"
#include "StructuredLogger.h"
#include "../net/HttpRequest.h"
#include "../net/HttpResponse.h"
#include <memory>
#include <chrono>
#include <functional>

namespace base {

/**
 * @brief HTTP指标中间件
 * 
 * 用于自动收集HTTP请求的指标数据，包括请求数量、响应时间等
 */
class HttpMetricsMiddleware {
public:
    using HttpHandler = std::function<void(const HttpRequest&, HttpResponse*)>;

    explicit HttpMetricsMiddleware(std::shared_ptr<MetricsService> metricsService);
    ~HttpMetricsMiddleware() = default;

    // 禁止拷贝和移动
    HttpMetricsMiddleware(const HttpMetricsMiddleware&) = delete;
    HttpMetricsMiddleware& operator=(const HttpMetricsMiddleware&) = delete;
    HttpMetricsMiddleware(HttpMetricsMiddleware&&) = delete;
    HttpMetricsMiddleware& operator=(HttpMetricsMiddleware&&) = delete;

    /**
     * @brief 包装HTTP处理函数，添加指标收集功能
     * @param handler 原始的HTTP处理函数
     * @return 包装后的HTTP处理函数
     */
    HttpHandler wrapHandler(HttpHandler handler);

    /**
     * @brief 处理/metrics端点请求
     * @param req HTTP请求
     * @param resp HTTP响应
     */
    void handleMetricsRequest(const HttpRequest& req, HttpResponse* resp);

private:
    std::shared_ptr<MetricsService> metricsService_;

    std::string getMethodString(HttpRequest::Method method) const;
};

} // namespace base
