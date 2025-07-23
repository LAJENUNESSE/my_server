#include "StructuredLogger.h"
#include "spdlog/sinks/stdout_color_sinks.h"
#include "spdlog/sinks/basic_file_sink.h"
#include "spdlog/sinks/rotating_file_sink.h"
#include <chrono>
#include <iomanip>
#include <sstream>

namespace base {

// ============================================================================
// JsonLogFormatter Implementation
// ============================================================================

void JsonLogFormatter::format(const spdlog::details::log_msg& msg, spdlog::memory_buf_t& dest) {
    nlohmann::json logEntry;
    
    // 基础字段
    logEntry["timestamp"] = formatTimestamp(msg.time);
    logEntry["level"] = levelToString(msg.level);
    logEntry["message"] = std::string(msg.payload.begin(), msg.payload.end());
    logEntry["logger"] = std::string(msg.logger_name.begin(), msg.logger_name.end());
    
    // 添加trace_id（如果存在）
    if (TraceContext::hasTraceId()) {
        logEntry["trace_id"] = TraceContext::getTraceId();
    }
    
    // 添加源码位置信息（如果可用）
    if (msg.source.filename) {
        logEntry["source"] = {
            {"file", msg.source.filename},
            {"line", msg.source.line},
            {"function", msg.source.funcname ? msg.source.funcname : ""}
        };
    }
    
    // 添加线程信息
    logEntry["thread_id"] = msg.thread_id;
    
    // 序列化为JSON字符串
    std::string jsonStr = logEntry.dump() + "\n";
    dest.append(jsonStr.data(), jsonStr.data() + jsonStr.size());
}

std::unique_ptr<spdlog::formatter> JsonLogFormatter::clone() const {
    return std::make_unique<JsonLogFormatter>();
}

std::string JsonLogFormatter::levelToString(spdlog::level::level_enum level) const {
    switch (level) {
        case spdlog::level::trace: return "TRACE";
        case spdlog::level::debug: return "DEBUG";
        case spdlog::level::info: return "INFO";
        case spdlog::level::warn: return "WARN";
        case spdlog::level::err: return "ERROR";
        case spdlog::level::critical: return "CRITICAL";
        case spdlog::level::off: return "OFF";
        default: return "UNKNOWN";
    }
}

std::string JsonLogFormatter::formatTimestamp(const std::chrono::system_clock::time_point& time) const {
    auto time_t = std::chrono::system_clock::to_time_t(time);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        time.time_since_epoch()) % 1000;
    
    std::ostringstream oss;
    oss << std::put_time(std::gmtime(&time_t), "%Y-%m-%dT%H:%M:%S")
        << "." << std::setfill('0') << std::setw(3) << ms.count() << "Z";
    
    return oss.str();
}

// ============================================================================
// StructuredLogger Implementation
// ============================================================================

std::shared_ptr<spdlog::logger> StructuredLogger::logger_;
bool StructuredLogger::initialized_ = false;

void StructuredLogger::initialize(spdlog::level::level_enum logLevel,
                                 bool enableConsole,
                                 bool enableFile,
                                 const std::string& logFilePath) {
    if (initialized_) {
        return; // 已经初始化过了
    }
    
    std::vector<spdlog::sink_ptr> sinks;
    
    // 控制台输出
    if (enableConsole) {
        auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
        consoleSink->set_formatter(std::make_unique<JsonLogFormatter>());
        sinks.push_back(consoleSink);
    }
    
    // 文件输出
    if (enableFile && !logFilePath.empty()) {
        // 使用轮转文件sink，每个文件最大10MB，保留5个文件
        auto fileSink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            logFilePath, 1024 * 1024 * 10, 5);
        fileSink->set_formatter(std::make_unique<JsonLogFormatter>());
        sinks.push_back(fileSink);
    }
    
    // 创建logger
    logger_ = std::make_shared<spdlog::logger>("structured", sinks.begin(), sinks.end());
    logger_->set_level(logLevel);
    logger_->flush_on(spdlog::level::warn); // 警告级别以上自动刷新
    
    // 设置为默认logger
    spdlog::set_default_logger(logger_);
    
    initialized_ = true;
    
    // 记录初始化日志
    base::StructuredLogger::logWithFields(spdlog::level::info, "Structured logging system initialized", nlohmann::json{
        {"console_enabled", enableConsole},
        {"file_enabled", enableFile},
        {"log_file", logFilePath},
        {"log_level", levelToString(logLevel)}
    });
}

std::shared_ptr<spdlog::logger> StructuredLogger::getLogger() {
    if (!initialized_) {
        // 如果没有初始化，使用默认配置初始化
        initialize();
    }
    return logger_;
}

void StructuredLogger::logWithFields(spdlog::level::level_enum level,
                                    const std::string& message,
                                    const nlohmann::json& extraFields) {
    auto logger = getLogger();
    if (!logger) return;
    
    // 创建增强的消息
    std::string enhancedMessage = message;
    if (!extraFields.empty()) {
        enhancedMessage += " | extra_fields: " + extraFields.dump();
    }
    
    logger->log(level, enhancedMessage);
}

void StructuredLogger::logHttpRequest(const std::string& method,
                                     const std::string& path,
                                     int statusCode,
                                     double duration,
                                     const std::string& clientIp) {
    nlohmann::json fields = {
        {"type", "http_request"},
        {"http_method", method},
        {"http_path", path},
        {"http_status", statusCode},
        {"duration_ms", duration}
    };
    
    if (!clientIp.empty()) {
        fields["client_ip"] = clientIp;
    }
    
    std::string message = "HTTP " + method + " " + path + " -> " + std::to_string(statusCode);
    logWithFields(spdlog::level::info, message, fields);
}

void StructuredLogger::logError(const std::string& error,
                               const std::string& component,
                               const nlohmann::json& extraContext) {
    nlohmann::json fields = {
        {"type", "error"},
        {"error_message", error}
    };
    
    if (!component.empty()) {
        fields["component"] = component;
    }
    
    // 合并额外的上下文信息
    for (auto& [key, value] : extraContext.items()) {
        fields[key] = value;
    }
    
    logWithFields(spdlog::level::err, error, fields);
}

void StructuredLogger::logPerformance(const std::string& operation,
                                     double duration,
                                     const nlohmann::json& extraMetrics) {
    nlohmann::json fields = {
        {"type", "performance"},
        {"operation", operation},
        {"duration_ms", duration}
    };
    
    // 合并额外的性能指标
    for (auto& [key, value] : extraMetrics.items()) {
        fields[key] = value;
    }
    
    std::string message = "Performance: " + operation + " took " + std::to_string(duration) + "ms";
    logWithFields(spdlog::level::info, message, fields);
}

std::string StructuredLogger::levelToString(spdlog::level::level_enum level) {
    switch (level) {
        case spdlog::level::trace: return "TRACE";
        case spdlog::level::debug: return "DEBUG";
        case spdlog::level::info: return "INFO";
        case spdlog::level::warn: return "WARN";
        case spdlog::level::err: return "ERROR";
        case spdlog::level::critical: return "CRITICAL";
        case spdlog::level::off: return "OFF";
        default: return "UNKNOWN";
    }
}

} // namespace base
