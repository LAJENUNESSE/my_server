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
        // 记录请求开始时间
        auto startTime = std::chrono::high_resolution_clock::now();
        
        // 调用实际的处理函数
        handler(req, resp);
        
        // 计算处理时间
        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
        double durationMs = duration.count() / 1000.0; // 转换为毫秒
        
        // 记录指标
        std::string method = getMethodString(req.method());
        std::string path = req.path();
        int statusCode = static_cast<int>(resp->statusCode());
        
        metricsService_->recordHttpRequest(method, path, statusCode, durationMs);
        
        spdlog::debug("HTTP {} {} -> {} ({}ms)", method, path, statusCode, durationMs);
    };
}

void HttpMetricsMiddleware::handleMetricsRequest(const HttpRequest& req, HttpResponse* resp) {
    spdlog::debug("Handling /metrics request");
    
    try {
        std::string metricsData = metricsService_->getPrometheusMetrics();
        
        resp->setStatusCode(HttpResponse::k200Ok);
        resp->setStatusMessage("OK");
        resp->setContentType("text/plain; version=0.0.4; charset=utf-8");
        resp->setBody(metricsData);
        
        spdlog::debug("Metrics data provided, {} bytes", metricsData.size());
    } catch (const std::exception& e) {
        spdlog::error("Error generating metrics: {}", e.what());
        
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
