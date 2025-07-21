#pragma once

#include <string>
#include <functional>
#include <chrono>

namespace ErrorHandling {

/**
 * @brief 错误严重级别
 */
enum class ErrorLevel {
    INFO,       // 信息性错误，通常不需要特殊处理
    WARNING,    // 警告级别，可能需要注意但不会影响核心功能
    ERROR,      // 错误级别，会影响功能但不会导致程序崩溃
    CRITICAL    // 严重错误，可能导致程序无法继续运行
};

/**
 * @brief 系统调用错误处理器
 */
class SystemCallErrorHandler {
public:
    /**
     * @brief 处理系统调用错误
     * @param syscallName 系统调用名称
     * @param errorCode 错误码 (通常是 errno)
     * @param level 错误级别
     * @param context 错误上下文信息
     * @return 是否应该继续执行
     */
    static bool handleError(const std::string& syscallName, 
                           int errorCode, 
                           ErrorLevel level,
                           const std::string& context = "");

    /**
     * @brief 获取errno的详细描述
     * @param errorCode 错误码
     * @return 错误描述字符串
     */
    static std::string getErrorDescription(int errorCode);

    /**
     * @brief 判断错误是否可恢复
     * @param errorCode 错误码
     * @return 是否可恢复
     */
    static bool isRecoverableError(int errorCode);

    /**
     * @brief 带重试的系统调用执行器
     * @param operation 要执行的操作
     * @param operationName 操作名称
     * @param maxRetries 最大重试次数
     * @param retryDelay 重试延迟（毫秒）
     * @return 操作结果，-1表示失败
     */
    static int executeWithRetry(std::function<int()> operation,
                               const std::string& operationName,
                               int maxRetries = 3,
                               int retryDelay = 100);

private:
    static void logError(const std::string& syscallName,
                        int errorCode,
                        ErrorLevel level,
                        const std::string& context,
                        const std::string& errorDesc);
};

/**
 * @brief 网络错误处理器 - 专门处理网络相关的错误
 */
class NetworkErrorHandler {
public:
    /**
     * @brief 处理accept错误
     * @param errorCode 错误码
     * @param context 上下文信息
     * @return 是否应该继续接受新连接
     */
    static bool handleAcceptError(int errorCode, const std::string& context = "");

    /**
     * @brief 处理socket创建错误
     * @param errorCode 错误码
     * @param context 上下文信息
     * @return 是否应该继续
     */
    static bool handleSocketError(int errorCode, const std::string& context = "");

    /**
     * @brief 处理bind错误
     * @param errorCode 错误码
     * @param context 上下文信息
     * @return 是否应该继续
     */
    static bool handleBindError(int errorCode, const std::string& context = "");

    /**
     * @brief 处理listen错误
     * @param errorCode 错误码
     * @param context 上下文信息
     * @return 是否应该继续
     */
    static bool handleListenError(int errorCode, const std::string& context = "");
};

/**
 * @brief 资源错误处理器 - 处理资源相关的错误
 */
class ResourceErrorHandler {
public:
    /**
     * @brief 处理文件描述符耗尽错误
     * @param context 上下文信息
     * @return 是否应该继续
     */
    static bool handleFileDescriptorExhaustion(const std::string& context = "");

    /**
     * @brief 处理内存不足错误
     * @param context 上下文信息
     * @return 是否应该继续
     */
    static bool handleMemoryExhaustion(const std::string& context = "");
};

} // namespace ErrorHandling
