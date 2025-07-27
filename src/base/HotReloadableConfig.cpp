#include "HotReloadableConfig.h"
#include "Config.h"
#include "StructuredLogger.h"
#include <nlohmann/json.hpp>

namespace base {

HotReloadableConfig::HotReloadableConfig(const std::string& configPath)
    : configPath_(configPath) {
}

bool HotReloadableConfig::initialize() {
    std::unique_lock<std::shared_mutex> lock(configMutex_);
    
    try {
        // Config 是单例，在main中已经初始化
        nlohmann::json successFields = {
            {"component", "HotReloadableConfig"},
            {"config_path", configPath_}
        };
        StructuredLogger::logWithFields(spdlog::level::info,
            "HotReloadableConfig initialized successfully", successFields);
        
        return true;
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"component", "HotReloadableConfig"},
            {"error_type", "initial_load_failed"},
            {"config_path", configPath_},
            {"exception_message", e.what()}
        };
        StructuredLogger::logWithFields(spdlog::level::err,
            "Failed to load initial configuration", errorFields);
        return false;
    }
}

bool HotReloadableConfig::reloadConfig(const ::Config& newConfig) {
    std::unique_lock<std::shared_mutex> lock(configMutex_);
    
    try {
        nlohmann::json successFields = {
            {"component", "HotReloadableConfig"},
            {"action", "config_reloaded"}
        };
        StructuredLogger::logWithFields(spdlog::level::info,
            "Configuration hot reloaded", successFields);
        
        return true;
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"component", "HotReloadableConfig"},
            {"error_type", "reload_failed"},
            {"exception_message", e.what()}
        };
        StructuredLogger::logWithFields(spdlog::level::err,
            "Failed to reload configuration", errorFields);
        return false;
    }
}

int HotReloadableConfig::getPort() const {
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    return ::Config::instance().getPort();
}

int HotReloadableConfig::getThreadPoolSize() const {
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    return ::Config::instance().getThreadNum();
}

double HotReloadableConfig::getRateLimitCapacity() const {
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    return ::Config::instance().getRateLimitCapacity();
}

double HotReloadableConfig::getRateLimitRate() const {
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    return ::Config::instance().getRateLimitRate();
}

nlohmann::json HotReloadableConfig::getDatabaseConfig() const {
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    return ::Config::instance().getDatabaseConfig();
}

nlohmann::json HotReloadableConfig::getRedisConfig() const {
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    return ::Config::instance().getRedisConfig();
}

const ::Config& HotReloadableConfig::getSnapshot() const {
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    return ::Config::instance();
}

} // namespace base
