#pragma once

#include <opentelemetry/sdk/trace/tracer_provider.h>
#include <opentelemetry/trace/provider.h>
#include <opentelemetry/trace/tracer.h>
#include <opentelemetry/trace/span.h>
#include <opentelemetry/context/propagation/global_propagator.h>
#include <opentelemetry/context/propagation/text_map_propagator.h>
#include <opentelemetry/exporters/otlp/otlp_http_exporter_factory.h>
#include <opentelemetry/exporters/otlp/otlp_http_exporter_options.h>
#include <opentelemetry/exporters/zipkin/zipkin_exporter_factory.h>
#include <opentelemetry/exporters/zipkin/zipkin_exporter_options.h>
#include <opentelemetry/sdk/trace/simple_processor_factory.h>
#include <opentelemetry/sdk/trace/batch_span_processor_factory.h>
#include <opentelemetry/sdk/resource/resource.h>
#include <opentelemetry/exporters/ostream/span_exporter_factory.h>
#include <memory>
#include <string>
#include <unordered_map>

namespace trace {

/**
 * OpenTelemetry追踪管理器
 * 替换现有的TraceContext系统，提供企业级分布式追踪能力
 */
class OpenTelemetryManager {
public:
    /**
     * 追踪导出器类型
     */
    enum class ExporterType {
        Console,    // 控制台输出（开发测试）
        OTLP_HTTP,  // OTLP HTTP导出器（生产推荐）
        Zipkin,     // Zipkin导出器
        Jaeger      // Jaeger导出器
    };

    /**
     * 配置结构
     */
    struct Config {
        std::string serviceName;
        std::string serviceVersion;
        std::string environment;
        ExporterType exporterType;
        std::string exporterEndpoint;
        bool enableBatching;
        int maxBatchSize;
        int batchTimeout;
        
        // 默认构造器
        Config() 
            : serviceName("my_server")
            , serviceVersion("3.0.0")
            , environment("production")
            , exporterType(ExporterType::Console)
            , exporterEndpoint("http://localhost:4317")
            , enableBatching(true)
            , maxBatchSize(512)
            , batchTimeout(5000) {}
    };

private:
    Config config_;
    std::shared_ptr<opentelemetry::trace::TracerProvider> tracerProvider_;
    opentelemetry::nostd::shared_ptr<opentelemetry::trace::Tracer> tracer_;
    bool initialized_ = false;

public:
    explicit OpenTelemetryManager(const Config& config);
    OpenTelemetryManager(); // 默认构造器
    ~OpenTelemetryManager();

    /**
     * 初始化OpenTelemetry追踪系统
     */
    bool initialize();

    /**
     * 关闭追踪系统
     */
    void shutdown();

    /**
     * 获取追踪器实例
     */
    opentelemetry::nostd::shared_ptr<opentelemetry::trace::Tracer> getTracer() const;

    /**
     * 创建根Span（用于HTTP请求）
     */
    opentelemetry::nostd::shared_ptr<opentelemetry::trace::Span> createRootSpan(
        const std::string& operationName,
        const std::unordered_map<std::string, std::string>& attributes = {}
    );

    /**
     * 创建子Span（用于数据库、缓存等操作）
     */
    opentelemetry::nostd::shared_ptr<opentelemetry::trace::Span> createChildSpan(
        const opentelemetry::trace::Span& parentSpan,
        const std::string& operationName,
        const std::unordered_map<std::string, std::string>& attributes = {}
    );

    /**
     * 为HTTP请求设置标准属性
     */
    void setHttpAttributes(
        opentelemetry::trace::Span& span,
        const std::string& method,
        const std::string& url,
        const std::string& userAgent = "",
        int statusCode = 0
    );

    /**
     * 为数据库操作设置属性
     */
    void setDatabaseAttributes(
        opentelemetry::trace::Span& span,
        const std::string& operation,
        const std::string& table = "",
        const std::string& query = ""
    );

    /**
     * 为缓存操作设置属性
     */
    void setCacheAttributes(
        opentelemetry::trace::Span& span,
        const std::string& operation,
        const std::string& key = ""
    );

    /**
     * 记录异常到Span
     */
    void recordException(
        opentelemetry::trace::Span& span,
        const std::exception& exception
    );

    /**
     * 从HTTP头部提取trace context
     */
    opentelemetry::context::Context extractTraceContext(
        const std::unordered_map<std::string, std::string>& headers
    );

    /**
     * 将trace context注入到HTTP头部
     */
    void injectTraceContext(
        const opentelemetry::context::Context& context,
        std::unordered_map<std::string, std::string>& headers
    );

    /**
     * 获取当前Span的trace_id和span_id（用于日志关联）
     */
    std::pair<std::string, std::string> getCurrentTraceIds() const;

    /**
     * 检查是否已初始化
     */
    bool isInitialized() const { return initialized_; }

private:
    /**
     * 创建资源信息
     */
    opentelemetry::sdk::resource::Resource createResource();

    /**
     * 创建OTLP HTTP导出器
     */
    std::unique_ptr<opentelemetry::sdk::trace::SpanExporter> createOtlpExporter();

    /**
     * 创建Zipkin导出器
     */
    std::unique_ptr<opentelemetry::sdk::trace::SpanExporter> createZipkinExporter();

    /**
     * 创建控制台导出器
     */
    std::unique_ptr<opentelemetry::sdk::trace::SpanExporter> createConsoleExporter();
};

/**
 * RAII Span管理器，自动管理Span生命周期
 */
class ScopedSpan {
private:
    opentelemetry::nostd::shared_ptr<opentelemetry::trace::Span> span_;

public:
    explicit ScopedSpan(opentelemetry::nostd::shared_ptr<opentelemetry::trace::Span> span);
    ~ScopedSpan();

    // 删除拷贝构造和赋值
    ScopedSpan(const ScopedSpan&) = delete;
    ScopedSpan& operator=(const ScopedSpan&) = delete;

    // 支持移动语义
    ScopedSpan(ScopedSpan&&) = default;
    ScopedSpan& operator=(ScopedSpan&&) = default;

    /**
     * 获取Span引用
     */
    opentelemetry::trace::Span& getSpan() { return *span_; }

    /**
     * 设置Span属性
     */
    void setAttribute(const std::string& key, const std::string& value);
    void setAttribute(const std::string& key, int64_t value);
    void setAttribute(const std::string& key, double value);
    void setAttribute(const std::string& key, bool value);

    /**
     * 记录事件
     */
    void addEvent(const std::string& name, const std::unordered_map<std::string, std::string>& attributes = {});

    /**
     * 设置Span状态
     */
    void setStatus(opentelemetry::trace::StatusCode code, const std::string& description = "");

    /**
     * 记录异常
     */
    void recordException(const std::exception& exception);
};

} // namespace trace
