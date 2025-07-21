#include "ErrorHandler.h"
#include <cstring>
#include <errno.h>
#include <unistd.h>
#include <thread>
#include <iostream>

// 由于当前环境可能没有spdlog，我们使用简单的日志输出
// 在实际项目中，这里应该使用 spdlog
namespace {
    void logMessage(const std::string& level, const std::string& message) {
        std::cout << "[" << level << "] " << message << std::endl;
    }
}

namespace ErrorHandling {

bool SystemCallErrorHandler::handleError(const std::string& syscallName, 
                                        int errorCode, 
                                        ErrorLevel level,
                                        const std::string& context) {
    std::string errorDesc = getErrorDescription(errorCode);
    logError(syscallName, errorCode, level, context, errorDesc);
    
    // 根据错误级别决定是否继续执行
    switch (level) {
        case ErrorLevel::CRITICAL:
            return false; // 严重错误，不应继续
        case ErrorLevel::ERROR:
            return !isRecoverableError(errorCode); // 可恢复错误可以继续
        case ErrorLevel::WARNING:
        case ErrorLevel::INFO:
            return true; // 警告和信息级别可以继续
    }
    return true;
}

std::string SystemCallErrorHandler::getErrorDescription(int errorCode) {
    switch (errorCode) {
        case EACCES:
            return "Permission denied";
        case EADDRINUSE:
            return "Address already in use";
        case EADDRNOTAVAIL:
            return "Address not available";
        case EAGAIN:
#if EAGAIN != EWOULDBLOCK
        case EWOULDBLOCK:
#endif
            return "Resource temporarily unavailable (would block)";
        case EBADF:
            return "Bad file descriptor";
        case ECONNABORTED:
            return "Connection aborted";
        case ECONNREFUSED:
            return "Connection refused";
        case ECONNRESET:
            return "Connection reset by peer";
        case EFAULT:
            return "Bad address";
        case EINTR:
            return "Interrupted system call";
        case EINVAL:
            return "Invalid argument";
        case EMFILE:
            return "Too many open files (per process limit)";
        case ENFILE:
            return "Too many open files (system limit)";
        case ENOBUFS:
            return "No buffer space available";
        case ENOMEM:
            return "Out of memory";
        case ENOTCONN:
            return "Socket is not connected";
        case ENOTSOCK:
            return "Not a socket";
        case EPIPE:
            return "Broken pipe";
        case EPROTONOSUPPORT:
            return "Protocol not supported";
        case ETIMEDOUT:
            return "Connection timed out";
        default:
            return std::string("Unknown error: ") + strerror(errorCode);
    }
}

bool SystemCallErrorHandler::isRecoverableError(int errorCode) {
    switch (errorCode) {
        case EAGAIN:
#if EAGAIN != EWOULDBLOCK
        case EWOULDBLOCK:
#endif
        case EINTR:
        case ECONNABORTED:
        case EMFILE:
        case ENFILE:
        case ENOBUFS:
            return true;
        default:
            return false;
    }
}

int SystemCallErrorHandler::executeWithRetry(std::function<int()> operation,
                                            const std::string& operationName,
                                            int maxRetries,
                                            int retryDelay) {
    for (int attempt = 0; attempt <= maxRetries; ++attempt) {
        int result = operation();
        
        if (result >= 0) {
            if (attempt > 0) {
                logMessage("INFO", operationName + " succeeded after " + 
                          std::to_string(attempt) + " retries");
            }
            return result;
        }
        
        int errorCode = errno;
        
        if (!isRecoverableError(errorCode) || attempt == maxRetries) {
            handleError(operationName, errorCode, ErrorLevel::ERROR, 
                       "Failed after " + std::to_string(attempt) + " retries");
            return -1;
        }
        
        logMessage("WARNING", operationName + " failed (attempt " + 
                  std::to_string(attempt + 1) + "/" + std::to_string(maxRetries + 1) + 
                  "): " + getErrorDescription(errorCode) + ". Retrying...");
        
        if (retryDelay > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(retryDelay));
        }
    }
    
    return -1;
}

void SystemCallErrorHandler::logError(const std::string& syscallName,
                                     int errorCode,
                                     ErrorLevel level,
                                     const std::string& context,
                                     const std::string& errorDesc) {
    std::string levelStr;
    switch (level) {
        case ErrorLevel::INFO: levelStr = "INFO"; break;
        case ErrorLevel::WARNING: levelStr = "WARNING"; break;
        case ErrorLevel::ERROR: levelStr = "ERROR"; break;
        case ErrorLevel::CRITICAL: levelStr = "CRITICAL"; break;
    }
    
    std::string message = syscallName + " failed with errno " + 
                         std::to_string(errorCode) + ": " + errorDesc;
    
    if (!context.empty()) {
        message += " (Context: " + context + ")";
    }
    
    logMessage(levelStr, message);
}

// 网络错误处理器实现
bool NetworkErrorHandler::handleAcceptError(int errorCode, const std::string& context) {
    switch (errorCode) {
        case EAGAIN:
#if EAGAIN != EWOULDBLOCK
        case EWOULDBLOCK:
#endif
            // 没有连接等待接受，这是正常的
            return true;
        case EINTR:
            // 被信号中断，可以重试
            SystemCallErrorHandler::handleError("accept", errorCode, ErrorLevel::INFO, context);
            return true;
        case ECONNABORTED:
            // 连接被中止，记录警告但继续
            SystemCallErrorHandler::handleError("accept", errorCode, ErrorLevel::WARNING, context);
            return true;
        case EMFILE:
        case ENFILE:
            // 文件描述符耗尽，这是严重问题
            SystemCallErrorHandler::handleError("accept", errorCode, ErrorLevel::ERROR, context);
            ResourceErrorHandler::handleFileDescriptorExhaustion(context);
            return true; // 但我们仍然继续尝试
        case ENOMEM:
            // 内存不足
            SystemCallErrorHandler::handleError("accept", errorCode, ErrorLevel::ERROR, context);
            ResourceErrorHandler::handleMemoryExhaustion(context);
            return true;
        default:
            // 其他错误
            SystemCallErrorHandler::handleError("accept", errorCode, ErrorLevel::ERROR, context);
            return false;
    }
}

bool NetworkErrorHandler::handleSocketError(int errorCode, const std::string& context) {
    SystemCallErrorHandler::handleError("socket", errorCode, ErrorLevel::CRITICAL, context);
    return false; // socket创建失败通常是严重问题
}

bool NetworkErrorHandler::handleBindError(int errorCode, const std::string& context) {
    ErrorLevel level = (errorCode == EADDRINUSE) ? ErrorLevel::CRITICAL : ErrorLevel::ERROR;
    SystemCallErrorHandler::handleError("bind", errorCode, level, context);
    return false; // bind失败通常意味着无法启动服务
}

bool NetworkErrorHandler::handleListenError(int errorCode, const std::string& context) {
    SystemCallErrorHandler::handleError("listen", errorCode, ErrorLevel::CRITICAL, context);
    return false; // listen失败意味着无法接受连接
}

// 资源错误处理器实现
bool ResourceErrorHandler::handleFileDescriptorExhaustion(const std::string& context) {
    logMessage("WARNING", std::string("File descriptor exhaustion detected. ") +
              "Consider increasing ulimit or reviewing connection management. " +
              "Context: " + context);
    
    // 可以在这里添加一些清理逻辑，比如关闭空闲连接
    // 或者通知应用程序进行资源清理
    
    return true;
}

bool ResourceErrorHandler::handleMemoryExhaustion(const std::string& context) {
    logMessage("ERROR", std::string("Memory exhaustion detected. ") +
              "System may be under high load. Context: " + context);
    
    // 可以在这里添加内存清理逻辑
    // 或者通知应用程序降低内存使用
    
    return true;
}

} // namespace ErrorHandling
