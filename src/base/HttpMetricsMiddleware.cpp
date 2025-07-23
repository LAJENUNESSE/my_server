#include "HttpMetricsMiddleware.h"
#include "spdlog/spdlog.h"

namespace base {

HttpMetricsMiddleware::HttpMetricsMiddleware(std::shared_ptr<MetricsService> metricsService) 
    : metricsService_(metricsService) {
    if (!metricsService_) {
        throw std::invalid_argument("MetricsService cannot be null");
    }
    spdlog::debug("HttpMetricsMiddleware initialized");
}

HttpMetricsMiddleware::HttpHandler HttpMetricsMiddleware::wrapHandler(HttpHandler handler) {
    return [this, handler](const HttpRequest& req, HttpResponse* resp) {
        // 生成或获取trace_id
        std::string traceId = TraceIdGenerator::generateTraceId();
        TraceGuard traceGuard(traceId);
        
        // 记录请求开始时间
        auto startTime = std::chrono::high_resolution_clock::now();
        
        // 记录请求开始日志
        std::string method = getMethodString(req.method());
        std::string path = req.path();
        
        LOG_INFO_JSON("HTTP request started", {
            {"type", "http_request_start"},
            {"http_method", method},
            {"http_path", path},
            {"user_agent", req.getHeader("User-Agent")},
            {"content_type", req.getHeader("Content-Type")}
        });
        
        // 调用实际的处理函数
        handler(req, resp);
        
        // 计算处理时间
        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
        double durationMs = duration.count() / 1000.0; // 转换为毫秒
        
        // 记录指标
        int statusCode = static_cast<int>(resp->statusCode());
        metricsService_->recordHttpRequest(method, path, statusCode, durationMs);
        
        // 记录请求完成日志
        LOG_HTTP_REQUEST(method, path, statusCode, durationMs, "");
        
        LOG_INFO_JSON("HTTP request completed", {
            {"type", "http_request_end"},
            {"http_method", method},
            {"http_path", path},
            {"http_status", statusCode},
            {"duration_ms", durationMs},
            {"response_size", resp->body().size()}
        });
    };
}

void HttpMetricsMiddleware::handleMetricsRequest(const HttpRequest& req, HttpResponse* resp) {
    LOG_DEBUG_JSON("Handling metrics request");
    
    try {
        std::string metricsData = metricsService_->getPrometheusMetrics();
        
        resp->setStatusCode(HttpResponse::k200Ok);
        resp->setStatusMessage("OK");
        resp->setContentType("text/plain; version=0.0.4; charset=utf-8");
        resp->setBody(metricsData);
        
        LOG_DEBUG_JSON("Metrics data provided", {
            {"response_size_bytes", metricsData.size()}
        });
    } catch (const std::exception& e) {
        base::StructuredLogger::logError("Error generating metrics", "HttpMetricsMiddleware", {
            {"error_type", "metrics_generation_failed"},
            {"exception_message", e.what()}
        });
        
        resp->setStatusCode(HttpResponse::k500InternalError);
        resp->setContentType("text/plain");
        resp->setBody("Error generating metrics");
    }
}

std::string HttpMetricsMiddleware::getMethodString(HttpRequest::Method method) const {
    switch (method) {
        case HttpRequest::kGet:
            return "GET";
        case HttpRequest::kPost:
            return "POST";
        case HttpRequest::kPut:
            return "PUT";
        case HttpRequest::kDelete:
            return "DELETE";
        case HttpRequest::kHead:
            return "HEAD";
        default:
            return "UNKNOWN";
    }
}

} // namespace base
