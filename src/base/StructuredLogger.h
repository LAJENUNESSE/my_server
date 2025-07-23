#pragma once

#include "TraceContext.h"
#include "spdlog/spdlog.h"
#include "spdlog/formatter.h"
#include "nlohmann/json.hpp"
#include <memory>
#include <string>

namespace base {

/**
 * @brief JSON结构化日志格式化器
 * 
 * 将所有日志输出为JSON格式，自动包含trace_id、时间戳、日志级别等信息
 */
class JsonLogFormatter : public spdlog::formatter {
public:
    JsonLogFormatter() = default;
    ~JsonLogFormatter() override = default;

    void format(const spdlog::details::log_msg& msg, spdlog::memory_buf_t& dest) override;
    std::unique_ptr<spdlog::formatter> clone() const override;

private:
    std::string levelToString(spdlog::level::level_enum level) const;
    std::string formatTimestamp(const std::chrono::system_clock::time_point& time) const;
};

/**
 * @brief 结构化日志服务
 * 
 * 管理结构化日志的配置和输出
 */
class StructuredLogger {
public:
    /**
     * @brief 初始化结构化日志系统
     * @param logLevel 日志级别
     * @param enableConsole 是否启用控制台输出
     * @param enableFile 是否启用文件输出
     * @param logFilePath 日志文件路径（如果启用文件输出）
     */
    static void initialize(spdlog::level::level_enum logLevel = spdlog::level::info,
                          bool enableConsole = true,
                          bool enableFile = false,
                          const std::string& logFilePath = "");

    /**
     * @brief 获取默认的结构化日志器
     * @return spdlog日志器的共享指针
     */
    static std::shared_ptr<spdlog::logger> getLogger();

    /**
     * @brief 记录带有额外字段的结构化日志
     * @param level 日志级别
     * @param message 日志消息
     * @param extraFields 额外的JSON字段
     */
    static void logWithFields(spdlog::level::level_enum level,
                             const std::string& message,
                             const nlohmann::json& extraFields = {});

    /**
     * @brief 记录HTTP请求日志
     * @param method HTTP方法
     * @param path 请求路径
     * @param statusCode 响应状态码
     * @param duration 处理时间(毫秒)
     * @param clientIp 客户端IP
     */
    static void logHttpRequest(const std::string& method,
                              const std::string& path,
                              int statusCode,
                              double duration,
                              const std::string& clientIp = "");

    /**
     * @brief 记录错误日志
     * @param error 错误消息
     * @param component 组件名称
     * @param extraContext 额外的上下文信息
     */
    static void logError(const std::string& error,
                        const std::string& component = "",
                        const nlohmann::json& extraContext = {});

    /**
     * @brief 记录性能日志
     * @param operation 操作名称
     * @param duration 操作耗时(毫秒)
     * @param extraMetrics 额外的性能指标
     */
    static void logPerformance(const std::string& operation,
                              double duration,
                              const nlohmann::json& extraMetrics = {});

private:
    static std::shared_ptr<spdlog::logger> logger_;
    static bool initialized_;
    
    static std::string levelToString(spdlog::level::level_enum level);
};

} // namespace base

// 便捷的宏定义，自动包含文件名和行号
#define LOG_TRACE_JSON(msg, ...) \
    base::StructuredLogger::logWithFields(spdlog::level::trace, msg, ##__VA_ARGS__)

#define LOG_DEBUG_JSON(msg, ...) \
    base::StructuredLogger::logWithFields(spdlog::level::debug, msg, ##__VA_ARGS__)

#define LOG_INFO_JSON(msg, ...) \
    base::StructuredLogger::logWithFields(spdlog::level::info, msg, ##__VA_ARGS__)

#define LOG_WARN_JSON(msg, ...) \
    base::StructuredLogger::logWithFields(spdlog::level::warn, msg, ##__VA_ARGS__)

#define LOG_ERROR_JSON(msg, ...) \
    base::StructuredLogger::logWithFields(spdlog::level::err, msg, ##__VA_ARGS__)

#define LOG_HTTP_REQUEST(method, path, status, duration, ip) \
    base::StructuredLogger::logHttpRequest(method, path, status, duration, ip)

#define LOG_ERROR_WITH_CONTEXT(error, component, context) \
    base::StructuredLogger::logError(error, component, context)

#define LOG_PERFORMANCE(operation, duration, metrics) \
    base::StructuredLogger::logPerformance(operation, duration, metrics)
