#include "EnhancedHttpTracingMiddleware.h"
#include <opentelemetry/context/context.h>
#include <spdlog/spdlog.h>
#include <chrono>

namespace base {

EnhancedHttpTracingMiddleware::EnhancedHttpTracingMiddleware(
    std::shared_ptr<trace::OpenTelemetryManager> tracingManager,
    std::shared_ptr<MetricsService> metricsService)
    : tracingManager_(tracingManager)
    , metricsService_(metricsService) {
    
    if (!tracingManager_) {
        throw std::invalid_argument("TracingManager cannot be null");
    }

    spdlog::debug("EnhancedHttpTracingMiddleware initialized with OpenTelemetry support");
}

EnhancedHttpTracingMiddleware::HttpHandler EnhancedHttpTracingMiddleware::wrapHandler(HttpHandler handler) {
    return [this, handler](const HttpRequest& request, HttpResponse* response) {
        auto startTime = std::chrono::steady_clock::now();
        
        // 1. 从HTTP请求提取追踪上下文
        auto requestHeaders = extractHeadersFromRequest(request);
        auto parentContext = tracingManager_->extractTraceContext(requestHeaders);
        
        // 2. 创建根Span
        std::string operationName = "HTTP " + getMethodString(request.method()) + " " + request.path();
        
        std::unordered_map<std::string, std::string> spanAttributes = {
            {"http.method", getMethodString(request.method())},
            {"http.url", buildFullUrl(request)},
            {"http.route", request.path()},
            {"http.scheme", "http"},
            {"user_agent.original", request.getHeader("User-Agent")}
        };

        // 创建根Span
        auto rootSpan = tracingManager_->createRootSpan(operationName, spanAttributes);
        if (!rootSpan) {
            spdlog::warn("Failed to create root span, falling back to handler without tracing");
            handler(request, response);
            return;
        }

        // 3. 创建ScopedSpan进行RAII管理
        trace::ScopedSpan scopedSpan(rootSpan);
        
        // 4. 设置HTTP请求属性
        tracingManager_->setHttpAttributes(
            scopedSpan.getSpan(),
            getMethodString(request.method()),
            buildFullUrl(request),
            request.getHeader("User-Agent")
        );

        // 5. 生成trace_id用于结构化日志
        auto [traceId, spanId] = tracingManager_->getCurrentTraceIds();
        if (!traceId.empty()) {
            // 使用StructuredLogger记录请求开始
            base::StructuredLogger::logInfo("HTTP request started", "structured", {
                {"http_method", getMethodString(request.method())},
                {"http_path", request.path()},
                {"user_agent", request.getHeader("User-Agent")},
                {"content_type", request.getHeader("Content-Type")},
                {"type", "http_request_start"}
            }, traceId);
        }

        try {
            // 6. 执行原始处理器
            handler(request, response);
            
            // 7. 记录成功响应
            int statusCode = response->statusCode();
            scopedSpan.setAttribute("http.status_code", static_cast<int64_t>(statusCode));
            scopedSpan.setAttribute("http.response.size", static_cast<int64_t>(response->body().size()));
            
            // 设置HTTP响应属性
            tracingManager_->setHttpAttributes(
                scopedSpan.getSpan(),
                getMethodString(request.method()),
                buildFullUrl(request),
                request.getHeader("User-Agent"),
                statusCode
            );

            // 根据状态码设置Span状态
            if (statusCode >= 400) {
                scopedSpan.setStatus(opentelemetry::trace::StatusCode::kError, 
                                   "HTTP " + std::to_string(statusCode));
            } else {
                scopedSpan.setStatus(opentelemetry::trace::StatusCode::kOk);
            }

        } catch (const std::exception& e) {
            // 8. 记录异常
            scopedSpan.recordException(e);
            scopedSpan.setAttribute("error", true);
            
            if (!traceId.empty()) {
                base::StructuredLogger::logError("HTTP request failed", "structured", {
                    {"http_method", getMethodString(request.method())},
                    {"http_path", request.path()},
                    {"error", e.what()},
                    {"type", "http_request_error"}
                }, traceId);
            }
            
            // 重新抛出异常
            throw;
        }

        // 9. 计算处理时间并记录指标
        auto endTime = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
        
        scopedSpan.setAttribute("http.request.duration_ms", static_cast<double>(duration.count()));

        // 10. 记录到MetricsService（如果可用）
        if (metricsService_) {
            metricsService_->recordConnection("new_connection");
            metricsService_->recordHttpRequest(
                getMethodString(request.method()), 
                request.path(), 
                response->statusCode(), 
                duration.count()
            );
        }

        // 11. 结构化日志记录请求完成
        if (!traceId.empty()) {
            base::StructuredLogger::logInfo("HTTP request completed", "structured", {
                {"http_method", getMethodString(request.method())},
                {"http_path", request.path()},
                {"http_status", std::to_string(response->statusCode())},
                {"duration_ms", std::to_string(duration.count())},
                {"response_size", std::to_string(response->body().size())},
                {"type", "http_request_end"}
            }, traceId);
        }

        // 12. 将追踪信息注入响应头（用于下游服务）
        std::unordered_map<std::string, std::string> responseHeaders;
        tracingManager_->injectTraceContext(parentContext, responseHeaders);
        injectTracingHeaders(response, responseHeaders);
    };
}

void EnhancedHttpTracingMiddleware::handleMetricsRequest(const HttpRequest& req, HttpResponse* resp) {
    if (!metricsService_) {
        resp->setStatusCode(HttpResponse::k503ServiceUnavailable);
        resp->setBody("{\"error\":\"Metrics service not available\"}");
        resp->addHeader("Content-Type", "application/json");
        return;
    }

    // 创建metrics端点的Span
    auto span = tracingManager_->createRootSpan("HTTP GET /metrics", {
        {"http.method", "GET"},
        {"http.route", "/metrics"},
        {"endpoint.type", "metrics"}
    });

    trace::ScopedSpan scopedSpan(span);

    try {
        std::string metrics = metricsService_->exportPrometheusMetrics();
        
        resp->setStatusCode(HttpResponse::k200Ok);
        resp->setBody(metrics);
        resp->addHeader("Content-Type", "text/plain; version=0.0.4; charset=utf-8");
        
        scopedSpan.setAttribute("metrics.export.size", static_cast<int64_t>(metrics.size()));
        scopedSpan.setStatus(opentelemetry::trace::StatusCode::kOk);
        
    } catch (const std::exception& e) {
        scopedSpan.recordException(e);
        
        resp->setStatusCode(HttpResponse::k500InternalServerError);
        resp->setBody("{\"error\":\"Failed to export metrics\"}");
        resp->addHeader("Content-Type", "application/json");
    }
}

std::unique_ptr<trace::ScopedSpan> EnhancedHttpTracingMiddleware::createDatabaseSpan(
    const std::string& operationName,
    const std::string& table,
    const std::string& query) {
    
    // 获取当前活跃的Span作为父Span
    auto tracer = tracingManager_->getTracer();
    if (!tracer) {
        return nullptr;
    }

    auto currentSpan = tracer->GetCurrentSpan();
    if (!currentSpan || !currentSpan->GetContext().IsValid()) {
        spdlog::debug("No active span found for database operation");
        return nullptr;
    }

    // 创建数据库操作的子Span
    auto dbSpan = tracingManager_->createChildSpan(*currentSpan, operationName);
    if (!dbSpan) {
        return nullptr;
    }

    // 设置数据库属性
    tracingManager_->setDatabaseAttributes(*dbSpan, operationName, table, query);
    
    return std::make_unique<trace::ScopedSpan>(std::move(dbSpan));
}

std::unique_ptr<trace::ScopedSpan> EnhancedHttpTracingMiddleware::createCacheSpan(
    const std::string& operationName,
    const std::string& key) {
    
    // 获取当前活跃的Span作为父Span
    auto tracer = tracingManager_->getTracer();
    if (!tracer) {
        return nullptr;
    }

    auto currentSpan = tracer->GetCurrentSpan();
    if (!currentSpan || !currentSpan->GetContext().IsValid()) {
        spdlog::debug("No active span found for cache operation");
        return nullptr;
    }

    // 创建缓存操作的子Span
    auto cacheSpan = tracingManager_->createChildSpan(*currentSpan, operationName);
    if (!cacheSpan) {
        return nullptr;
    }

    // 设置缓存属性
    tracingManager_->setCacheAttributes(*cacheSpan, operationName, key);
    
    return std::make_unique<trace::ScopedSpan>(std::move(cacheSpan));
}

std::pair<std::string, std::string> EnhancedHttpTracingMiddleware::getCurrentTraceIds() const {
    return tracingManager_->getCurrentTraceIds();
}

std::unordered_map<std::string, std::string> EnhancedHttpTracingMiddleware::extractHeadersFromRequest(
    const HttpRequest& request) {
    
    std::unordered_map<std::string, std::string> headers;
    
    // 提取OpenTelemetry标准的追踪头部
    auto traceHeader = request.getHeader("traceparent");
    if (!traceHeader.empty()) {
        headers["traceparent"] = traceHeader;
    }
    
    auto stateHeader = request.getHeader("tracestate");
    if (!stateHeader.empty()) {
        headers["tracestate"] = stateHeader;
    }
    
    // 兼容其他追踪头部格式
    auto xTraceId = request.getHeader("X-Trace-Id");
    if (!xTraceId.empty()) {
        headers["X-Trace-Id"] = xTraceId;
    }
    
    return headers;
}

void EnhancedHttpTracingMiddleware::injectTracingHeaders(
    HttpResponse* response, 
    const std::unordered_map<std::string, std::string>& headers) {
    
    for (const auto& [key, value] : headers) {
        response->addHeader(key, value);
    }
}

std::string EnhancedHttpTracingMiddleware::getMethodString(HttpRequest::Method method) const {
    switch (method) {
        case HttpRequest::Method::Get: return "GET";
        case HttpRequest::Method::Post: return "POST";
        case HttpRequest::Method::Put: return "PUT";
        case HttpRequest::Method::Delete: return "DELETE";
        case HttpRequest::Method::Patch: return "PATCH";
        case HttpRequest::Method::Head: return "HEAD";
        case HttpRequest::Method::Options: return "OPTIONS";
        default: return "UNKNOWN";
    }
}

std::string EnhancedHttpTracingMiddleware::buildFullUrl(const HttpRequest& request) const {
    std::string url = "http://localhost:9999" + request.path();
    
    // 添加查询参数（如果有）
    // 注意：HttpRequest类可能需要扩展以支持查询参数提取
    
    return url;
}

} // namespace base
