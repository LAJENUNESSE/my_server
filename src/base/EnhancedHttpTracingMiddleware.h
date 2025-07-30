#pragma once

#include "OpenTelemetryManager.h"
#include "MetricsService.h"
#include "StructuredLogger.h"
#include "../net/HttpRequest.h"
#include "../net/HttpResponse.h"
#include <memory>
#include <chrono>
#include <functional>
#include <string>
#include <unordered_map>

namespace base {

/**
 * @brief 增强的HTTP追踪中间件
 * 
 * 集成OpenTelemetry分布式追踪，替换原有的TraceContext系统
 * 提供完整的请求生命周期追踪和性能监控
 */
class EnhancedHttpTracingMiddleware {
public:
    using HttpHandler = std::function<void(const HttpRequest&, HttpResponse*)>;

    explicit EnhancedHttpTracingMiddleware(
        std::shared_ptr<trace::OpenTelemetryManager> tracingManager,
        std::shared_ptr<MetricsService> metricsService = nullptr
    );
    ~EnhancedHttpTracingMiddleware() = default;

    // 禁止拷贝和移动
    EnhancedHttpTracingMiddleware(const EnhancedHttpTracingMiddleware&) = delete;
    EnhancedHttpTracingMiddleware& operator=(const EnhancedHttpTracingMiddleware&) = delete;
    EnhancedHttpTracingMiddleware(EnhancedHttpTracingMiddleware&&) = delete;
    EnhancedHttpTracingMiddleware& operator=(EnhancedHttpTracingMiddleware&&) = delete;

    /**
     * @brief 包装HTTP处理函数，添加分布式追踪和指标收集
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

    /**
     * @brief 为数据库操作创建子Span
     * @param operationName 操作名称
     * @param table 表名
     * @param query SQL查询（可选）
     * @return ScopedSpan智能指针
     */
    std::unique_ptr<trace::ScopedSpan> createDatabaseSpan(
        const std::string& operationName,
        const std::string& table = "",
        const std::string& query = ""
    );

    /**
     * @brief 为缓存操作创建子Span
     * @param operationName 操作名称
     * @param key 缓存键（可选）
     * @return ScopedSpan智能指针
     */
    std::unique_ptr<trace::ScopedSpan> createCacheSpan(
        const std::string& operationName,
        const std::string& key = ""
    );

    /**
     * @brief 获取当前请求的trace和span ID（用于日志关联）
     * @return pair<trace_id, span_id>
     */
    std::pair<std::string, std::string> getCurrentTraceIds() const;

private:
    std::shared_ptr<trace::OpenTelemetryManager> tracingManager_;
    std::shared_ptr<MetricsService> metricsService_;

    /**
     * @brief 从HTTP请求提取追踪上下文
     */
    std::unordered_map<std::string, std::string> extractHeadersFromRequest(const HttpRequest& request);

    /**
     * @brief 将追踪上下文注入HTTP响应
     */
    void injectTracingHeaders(HttpResponse* response, const std::unordered_map<std::string, std::string>& headers);

    /**
     * @brief 获取HTTP方法字符串
     */
    std::string getMethodString(HttpRequest::Method method) const;

    /**
     * @brief 构建完整的URL路径
     */
    std::string buildFullUrl(const HttpRequest& request) const;
};

} // namespace base
