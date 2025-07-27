#pragma once

#include "Config.h"
#include <shared_mutex>
#include <string>
#include <functional>
#include <memory>
#include <thread>
#include <atomic>
#include <vector>
#include <sys/inotify.h>
#include <nlohmann/json.hpp>

namespace base {

/**
 * 支持热重载的配置类
 * 由于Config是单例，这个类主要提供线程安全的配置访问
 */
class HotReloadableConfig {
public:
    explicit HotReloadableConfig(const std::string& configPath);
    ~HotReloadableConfig() = default;

    // 初始化配置
    bool initialize();

    // 热重载配置通知（Config单例已经重新加载）
    bool reloadConfig(const ::Config& newConfig);

    // 线程安全的配置访问接口（直接访问Config单例）
    int getPort() const;
    int getThreadPoolSize() const;
    double getRateLimitCapacity() const;
    double getRateLimitRate() const;
    nlohmann::json getDatabaseConfig() const;
    nlohmann::json getRedisConfig() const;
    
    // 获取配置快照（直接返回Config单例的引用）
    const ::Config& getSnapshot() const;

private:
    mutable std::shared_mutex configMutex_;
    std::string configPath_;
};

} // namespace base
