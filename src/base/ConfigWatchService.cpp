#include "ConfigWatchService.h"
#include "Config.h"
#include "StructuredLogger.h"
#include "TraceContext.h"
#include <unistd.h>
#include <sys/inotify.h>
#include <sys/select.h>
#include <nlohmann/json.hpp>
#include <errno.h>
#include <chrono>
#include <thread>

namespace base {

ConfigWatchService::ConfigWatchService(const std::string& configPath) 
    : configPath_(configPath)
    , running_(false)
    , inotifyFd_(-1)
    , watchDescriptor_(-1) {
    
    nlohmann::json logFields = {
        {"component", "ConfigWatchService"},
        {"config_path", configPath_}
    };
    StructuredLogger::logWithFields(spdlog::level::debug, 
        "ConfigWatchService initialized", logFields);
}

ConfigWatchService::~ConfigWatchService() {
    stop();
}

void ConfigWatchService::start() {
    if (running_.load()) {
        nlohmann::json warnFields = {
            {"component", "ConfigWatchService"},
            {"reason", "already_running"}
        };
        StructuredLogger::logWithFields(spdlog::level::warn,
            "ConfigWatchService already running", warnFields);
        return;
    }
    
    // 初始化inotify
    inotifyFd_ = inotify_init();
    if (inotifyFd_ == -1) {
        nlohmann::json errorFields = {
            {"component", "ConfigWatchService"},
            {"error_type", "inotify_init_failed"},
            {"errno_value", errno}
        };
        StructuredLogger::logWithFields(spdlog::level::err,
            "Failed to initialize inotify", errorFields);
        return;
    }
    
    // 监控配置文件
    watchDescriptor_ = inotify_add_watch(inotifyFd_, configPath_.c_str(), 
                                        IN_MODIFY | IN_MOVE_SELF | IN_DELETE_SELF);
    if (watchDescriptor_ == -1) {
        nlohmann::json errorFields = {
            {"component", "ConfigWatchService"},
            {"error_type", "inotify_add_watch_failed"},
            {"config_path", configPath_},
            {"errno_value", errno}
        };
        StructuredLogger::logWithFields(spdlog::level::err,
            "Failed to add watch for config file", errorFields);
        close(inotifyFd_);
        inotifyFd_ = -1;
        return;
    }
    
    running_.store(true);
    watchThread_ = std::thread(&ConfigWatchService::watchFile, this);
    
    nlohmann::json successFields = {
        {"component", "ConfigWatchService"},
        {"config_path", configPath_},
        {"watch_descriptor", watchDescriptor_}
    };
    StructuredLogger::logWithFields(spdlog::level::info,
        "ConfigWatchService started successfully", successFields);
}

void ConfigWatchService::stop() {
    if (!running_.load()) {
        return;
    }
    
    running_.store(false);
    
    if (inotifyFd_ != -1) {
        if (watchDescriptor_ != -1) {
            inotify_rm_watch(inotifyFd_, watchDescriptor_);
            watchDescriptor_ = -1;
        }
        close(inotifyFd_);
        inotifyFd_ = -1;
    }
    
    if (watchThread_.joinable()) {
        watchThread_.join();
    }
    
    nlohmann::json logFields = {
        {"component", "ConfigWatchService"}
    };
    StructuredLogger::logWithFields(spdlog::level::info,
        "ConfigWatchService stopped", logFields);
}

void ConfigWatchService::onConfigChanged(ConfigChangeCallback callback) {
    callbacks_.push_back(std::move(callback));
}

void ConfigWatchService::watchFile() {
    constexpr size_t kEventSize = sizeof(struct inotify_event);
    constexpr size_t kBufferLength = 1024 * (kEventSize + 16);
    char buffer[kBufferLength];
    
    while (running_.load()) {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(inotifyFd_, &readfds);
        
        struct timeval timeout;
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;
        
        int result = select(inotifyFd_ + 1, &readfds, nullptr, nullptr, &timeout);
        
        if (result == -1) {
            if (errno == EINTR) {
                continue;
            }
            nlohmann::json errorFields = {
                {"component", "ConfigWatchService"},
                {"error_type", "select_failed"},
                {"errno_value", errno}
            };
            StructuredLogger::logWithFields(spdlog::level::err,
                "select() failed in config watch", errorFields);
            break;
        }
        
        if (result == 0) {
            // 超时，继续循环检查running_状态
            continue;
        }
        
        if (FD_ISSET(inotifyFd_, &readfds)) {
            ssize_t length = read(inotifyFd_, buffer, kBufferLength);
            if (length <= 0) {
                continue;
            }
            
            for (ssize_t i = 0; i < length;) {
                struct inotify_event* event = reinterpret_cast<struct inotify_event*>(&buffer[i]);
                
                if (event->mask & (IN_MODIFY | IN_MOVE_SELF | IN_DELETE_SELF)) {
                    handleFileChange();
                }
                
                i += kEventSize + event->len;
            }
        }
    }
}

void ConfigWatchService::handleFileChange() {
    auto traceId = TraceContext::getTraceId();
    
    nlohmann::json detectFields = {
        {"component", "ConfigWatchService"},
        {"config_path", configPath_},
        {"trace_id", traceId}
    };
    StructuredLogger::logWithFields(spdlog::level::info,
        "Configuration file change detected", detectFields);
    
    // 延迟一下，确保文件写入完成
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    
    if (reloadConfig()) {
        nlohmann::json successFields = {
            {"component", "ConfigWatchService"},
            {"trace_id", traceId}
        };
        StructuredLogger::logWithFields(spdlog::level::info,
            "Configuration reloaded successfully", successFields);
    }
}

bool ConfigWatchService::reloadConfig() {
    try {
        // 使用安全的重载方法，失败时不会退出程序
        bool reloadSuccess = ::Config::instance().safeReload(configPath_);
        
        if (!reloadSuccess) {
            nlohmann::json errorFields = {
                {"component", "ConfigWatchService"},
                {"error_type", "safe_reload_failed"},
                {"config_path", configPath_}
            };
            StructuredLogger::logWithFields(spdlog::level::err,
                "Configuration reload failed, keeping old configuration", errorFields);
            return false;
        }
        
        // 获取重新加载后的配置引用
        const ::Config& newConfig = ::Config::instance();
        
        // 通知所有注册的回调
        for (auto& callback : callbacks_) {
            try {
                callback(newConfig);
            } catch (const std::exception& e) {
                nlohmann::json errorFields = {
                    {"component", "ConfigWatchService"},
                    {"error_type", "callback_exception"},
                    {"exception_message", e.what()}
                };
                StructuredLogger::logWithFields(spdlog::level::err,
                    "Config change callback failed", errorFields);
                // 注意: 即使某个回调失败，我们仍然继续处理其他回调
            }
        }
        
        nlohmann::json successFields = {
            {"component", "ConfigWatchService"},
            {"config_path", configPath_},
            {"callbacks_count", callbacks_.size()}
        };
        StructuredLogger::logWithFields(spdlog::level::info,
            "Configuration reloaded and callbacks executed successfully", successFields);
        
        return true;
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"component", "ConfigWatchService"},
            {"error_type", "reload_exception"},
            {"exception_message", e.what()}
        };
        StructuredLogger::logWithFields(spdlog::level::err,
            "Exception during config reload", errorFields);
        return false;
    }
}

} // namespace base
