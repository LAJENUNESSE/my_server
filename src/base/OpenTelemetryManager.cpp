#include "OpenTelemetryManager.h"
#include <opentelemetry/exporters/ostream/span_exporter_factory.h>
#include <opentelemetry/sdk/trace/tracer_provider_factory.h>
#include <opentelemetry/trace/propagation/http_trace_context.h>
#include <opentelemetry/context/propagation/text_map_propagator.h>
#include <spdlog/spdlog.h>
#include <iostream>

namespace trace {

OpenTelemetryManager::OpenTelemetryManager(const Config& config) 
    : config_(config) {
}

OpenTelemetryManager::~OpenTelemetryManager() {
    shutdown();
}

bool OpenTelemetryManager::initialize() {
    if (initialized_) {
        spdlog::warn("OpenTelemetryManager already initialized");
        return true;
    }

    try {
        // 创建资源信息
        auto resource = createResource();

        // 创建导出器
        std::unique_ptr<opentelemetry::sdk::trace::SpanExporter> exporter;
        
        switch (config_.exporterType) {
            case ExporterType::OTLP_HTTP:
                exporter = createOtlpExporter();
                break;
            case ExporterType::Zipkin:
                exporter = createZipkinExporter();
                break;
            case ExporterType::Console:
            default:
                exporter = createConsoleExporter();
                break;
        }

        if (!exporter) {
            spdlog::error("Failed to create trace exporter");
            return false;
        }

        // 创建Span处理器
        std::unique_ptr<opentelemetry::sdk::trace::SpanProcessor> processor;
        
        if (config_.enableBatching) {
            // 批处理器配置
            opentelemetry::sdk::trace::BatchSpanProcessorOptions options;
            options.max_export_batch_size = config_.maxBatchSize;
            options.schedule_delay_millis = std::chrono::milliseconds(config_.batchTimeout);
            
            processor = opentelemetry::sdk::trace::BatchSpanProcessorFactory::Create(
                std::move(exporter), options);
        } else {
            // 简单处理器（立即导出）
            processor = opentelemetry::sdk::trace::SimpleSpanProcessorFactory::Create(
                std::move(exporter));
        }

        // 创建TracerProvider
        std::vector<std::unique_ptr<opentelemetry::sdk::trace::SpanProcessor>> processors;
        processors.push_back(std::move(processor));
        
        tracerProvider_ = opentelemetry::sdk::trace::TracerProviderFactory::Create(
            std::move(processors), resource);
        
        if (!tracerProvider_) {
            spdlog::error("Failed to create TracerProvider");
            return false;
        }

        // 设置全局TracerProvider
        opentelemetry::trace::Provider::SetTracerProvider(tracerProvider_);

        // 获取Tracer实例
        tracer_ = tracerProvider_->GetTracer(config_.serviceName, config_.serviceVersion);

        initialized_ = true;
        
        spdlog::info("OpenTelemetry initialized successfully | extra_fields: {{\"service\":\"{}\",\"version\":\"{}\",\"exporter_type\":\"{}\",\"endpoint\":\"{}\"}}",
                    config_.serviceName, config_.serviceVersion, 
                    static_cast<int>(config_.exporterType), config_.exporterEndpoint);
        
        return true;

    } catch (const std::exception& e) {
        spdlog::error("Failed to initialize OpenTelemetry: {}", e.what());
        return false;
    }
}

void OpenTelemetryManager::shutdown() {
    if (!initialized_) {
        return;
    }

    try {
        // 刷新并关闭TracerProvider
        if (tracerProvider_) {
            auto provider = std::static_pointer_cast<opentelemetry::sdk::trace::TracerProvider>(tracerProvider_);
            if (provider) {
                provider->ForceFlush(std::chrono::milliseconds(5000));
                provider->Shutdown();
            }
        }

        // 清理全局状态
        opentelemetry::trace::Provider::SetTracerProvider(
            opentelemetry::nostd::shared_ptr<opentelemetry::trace::TracerProvider>());

        tracerProvider_.reset();
        tracer_ = nullptr;
        initialized_ = false;

        spdlog::info("OpenTelemetry shutdown completed");

    } catch (const std::exception& e) {
        spdlog::error("Error during OpenTelemetry shutdown: {}", e.what());
    }
}

opentelemetry::nostd::shared_ptr<opentelemetry::trace::Tracer> OpenTelemetryManager::getTracer() const {
    return tracer_;
}

opentelemetry::nostd::shared_ptr<opentelemetry::trace::Span> OpenTelemetryManager::createRootSpan(
    const std::string& operationName,
    const std::unordered_map<std::string, std::string>& attributes) {
    
    if (!tracer_) {
        spdlog::warn("Tracer not initialized, cannot create span");
        return {};
    }

    // 创建Span
    auto span = tracer_->StartSpan(operationName);
    
    // 设置属性
    for (const auto& [key, value] : attributes) {
        span->SetAttribute(key, value);
    }

    return span;
}

opentelemetry::nostd::shared_ptr<opentelemetry::trace::Span> OpenTelemetryManager::createChildSpan(
    const opentelemetry::trace::Span& parentSpan,
    const std::string& operationName,
    const std::unordered_map<std::string, std::string>& attributes) {
    
    if (!tracer_) {
        spdlog::warn("Tracer not initialized, cannot create span");
        return {};
    }

    // 创建StartSpanOptions并设置父context
    opentelemetry::trace::StartSpanOptions options;
    options.parent = parentSpan.GetContext();

    // 创建子Span
    auto span = tracer_->StartSpan(operationName, options);
    
    // 设置属性
    for (const auto& [key, value] : attributes) {
        span->SetAttribute(key, value);
    }

    return span;
}

void OpenTelemetryManager::setHttpAttributes(
    opentelemetry::trace::Span& span,
    const std::string& method,
    const std::string& url,
    const std::string& userAgent,
    int statusCode) {
    
    // 使用标准HTTP属性
    span.SetAttribute("http.method", method);
    span.SetAttribute("http.url", url);
    
    if (!userAgent.empty()) {
        span.SetAttribute("http.user_agent", userAgent);
    }
    
    if (statusCode > 0) {
        span.SetAttribute("http.status_code", statusCode);
        
        // 根据状态码设置Span状态
        if (statusCode >= 400) {
            span.SetStatus(opentelemetry::trace::StatusCode::kError, 
                          "HTTP " + std::to_string(statusCode));
        } else {
            span.SetStatus(opentelemetry::trace::StatusCode::kOk);
        }
    }
}

void OpenTelemetryManager::setDatabaseAttributes(
    opentelemetry::trace::Span& span,
    const std::string& operation,
    const std::string& table,
    const std::string& query) {
    
    span.SetAttribute("db.system", "postgresql");
    span.SetAttribute("db.operation", operation);
    span.SetAttribute("db.name", "my_server_db");
    
    if (!table.empty()) {
        span.SetAttribute("db.table", table);
    }
    
    if (!query.empty()) {
        span.SetAttribute("db.statement", query);
    }
}

void OpenTelemetryManager::setCacheAttributes(
    opentelemetry::trace::Span& span,
    const std::string& operation,
    const std::string& key) {
    
    span.SetAttribute("cache.system", "redis");
    span.SetAttribute("cache.operation", operation);
    
    if (!key.empty()) {
        span.SetAttribute("cache.key", key);
    }
}

void OpenTelemetryManager::recordException(
    opentelemetry::trace::Span& span,
    const std::exception& exception) {
    
    span.SetStatus(opentelemetry::trace::StatusCode::kError, exception.what());
    
    // 记录异常事件
    std::unordered_map<std::string, opentelemetry::common::AttributeValue> attributes;
    attributes["exception.type"] = typeid(exception).name();
    attributes["exception.message"] = exception.what();
    
    span.AddEvent("exception", attributes);
}

std::pair<std::string, std::string> OpenTelemetryManager::getCurrentTraceIds() const {
    try {
        // 获取当前活跃的Span
        auto span = opentelemetry::trace::Provider::GetTracerProvider()
                    ->GetTracer("")->GetCurrentSpan();
        
        if (span && span->GetContext().IsValid()) {
            auto context = span->GetContext();
            
            // 提取trace_id和span_id
            char trace_id_buf[32];
            char span_id_buf[16];
            
            context.trace_id().ToLowerBase16(trace_id_buf);
            context.span_id().ToLowerBase16(span_id_buf);
            
            return {std::string(trace_id_buf, 32), std::string(span_id_buf, 16)};
        }
    } catch (const std::exception& e) {
        spdlog::debug("Failed to get current trace IDs: {}", e.what());
    }
    
    return {"", ""};
}

opentelemetry::sdk::resource::Resource OpenTelemetryManager::createResource() {
    // 创建服务资源信息
    auto resource_attributes = opentelemetry::sdk::resource::ResourceAttributes{
        {"service.name", config_.serviceName},
        {"service.version", config_.serviceVersion},
        {"service.environment", config_.environment}
    };
    
    return opentelemetry::sdk::resource::Resource::Create(resource_attributes);
}

std::unique_ptr<opentelemetry::sdk::trace::SpanExporter> OpenTelemetryManager::createOtlpExporter() {
    try {
        opentelemetry::exporter::otlp::OtlpHttpExporterOptions options;
        options.url = config_.exporterEndpoint;
        options.timeout = std::chrono::seconds(10);
        
        return opentelemetry::exporter::otlp::OtlpHttpExporterFactory::Create(options);
    } catch (const std::exception& e) {
        spdlog::error("Failed to create OTLP exporter: {}", e.what());
        return nullptr;
    }
}

std::unique_ptr<opentelemetry::sdk::trace::SpanExporter> OpenTelemetryManager::createZipkinExporter() {
    try {
        opentelemetry::exporter::zipkin::ZipkinExporterOptions options;
        options.endpoint = config_.exporterEndpoint;
        options.service_name = config_.serviceName;
        
        return opentelemetry::exporter::zipkin::ZipkinExporterFactory::Create(options);
    } catch (const std::exception& e) {
        spdlog::error("Failed to create Zipkin exporter: {}", e.what());
        return nullptr;
    }
}

std::unique_ptr<opentelemetry::sdk::trace::SpanExporter> OpenTelemetryManager::createConsoleExporter() {
    return opentelemetry::exporter::trace::OStreamSpanExporterFactory::Create();
}

// ScopedSpan 实现
ScopedSpan::ScopedSpan(opentelemetry::nostd::shared_ptr<opentelemetry::trace::Span> span)
    : span_(span) {
}

ScopedSpan::~ScopedSpan() {
    if (span_) {
        span_->End();
    }
}

void ScopedSpan::setAttribute(const std::string& key, const std::string& value) {
    if (span_) {
        span_->SetAttribute(key, value);
    }
}

void ScopedSpan::setAttribute(const std::string& key, int64_t value) {
    if (span_) {
        span_->SetAttribute(key, value);
    }
}

void ScopedSpan::setAttribute(const std::string& key, double value) {
    if (span_) {
        span_->SetAttribute(key, value);
    }
}

void ScopedSpan::setAttribute(const std::string& key, bool value) {
    if (span_) {
        span_->SetAttribute(key, value);
    }
}

void ScopedSpan::addEvent(const std::string& name, 
                         const std::unordered_map<std::string, std::string>& attributes) {
    if (span_) {
        std::unordered_map<std::string, opentelemetry::common::AttributeValue> otel_attributes;
        for (const auto& [key, value] : attributes) {
            otel_attributes[key] = value;
        }
        span_->AddEvent(name, otel_attributes);
    }
}

void ScopedSpan::setStatus(opentelemetry::trace::StatusCode code, const std::string& description) {
    if (span_) {
        span_->SetStatus(code, description);
    }
}

void ScopedSpan::recordException(const std::exception& exception) {
    if (span_) {
        span_->SetStatus(opentelemetry::trace::StatusCode::kError, exception.what());
        
        std::unordered_map<std::string, opentelemetry::common::AttributeValue> attributes;
        attributes["exception.type"] = typeid(exception).name();
        attributes["exception.message"] = exception.what();
        
        span_->AddEvent("exception", attributes);
    }
}

opentelemetry::context::Context OpenTelemetryManager::extractTraceContext(
    const std::unordered_map<std::string, std::string>& headers) {
    
    // 使用HTTP文本映射传播器从headers中提取trace context
    opentelemetry::trace::propagation::HttpTraceContext propagator;
    
    // 创建header reader
    class HeaderCarrier : public opentelemetry::context::propagation::TextMapCarrier {
    private:
        const std::unordered_map<std::string, std::string>& headers_;
    public:
        HeaderCarrier(const std::unordered_map<std::string, std::string>& headers) : headers_(headers) {}
        
        opentelemetry::nostd::string_view Get(opentelemetry::nostd::string_view key) const noexcept override {
            auto it = headers_.find(std::string(key));
            return it != headers_.end() ? opentelemetry::nostd::string_view(it->second) : "";
        }
        
        void Set(opentelemetry::nostd::string_view, opentelemetry::nostd::string_view) noexcept override {
            // 不支持设置（只读）
        }
    };
    
    HeaderCarrier carrier(headers);
    auto current_context = opentelemetry::context::RuntimeContext::GetCurrent();
    return propagator.Extract(carrier, current_context);
}

void OpenTelemetryManager::injectTraceContext(
    const opentelemetry::context::Context& context,
    std::unordered_map<std::string, std::string>& headers) {
    
    // 使用HTTP文本映射传播器将trace context注入到headers中
    opentelemetry::trace::propagation::HttpTraceContext propagator;
    
    // 创建header writer
    class HeaderCarrier : public opentelemetry::context::propagation::TextMapCarrier {
    private:
        std::unordered_map<std::string, std::string>& headers_;
    public:
        HeaderCarrier(std::unordered_map<std::string, std::string>& headers) : headers_(headers) {}
        
        opentelemetry::nostd::string_view Get(opentelemetry::nostd::string_view key) const noexcept override {
            auto it = headers_.find(std::string(key));
            return it != headers_.end() ? opentelemetry::nostd::string_view(it->second) : "";
        }
        
        void Set(opentelemetry::nostd::string_view key, opentelemetry::nostd::string_view value) noexcept override {
            headers_[std::string(key)] = std::string(value);
        }
    };
    
    HeaderCarrier carrier(headers);
    propagator.Inject(carrier, context);
}

} // namespace trace
