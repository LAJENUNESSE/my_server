#pragma once

#include <string>
#include <functional>
#include <memory>
#include <thread>
#include <atomic>
#include <vector>
#include <sys/inotify.h>

// 前向声明全局Config类
class Config;

namespace base {

/**
 * ConfigWatchService - 配置文件热重载监控服务
 * 
 * 使用Linux inotify API监控配置文件变化，实现零停机配置更新
 * 符合架构契约：通过扩展而非修改提供热重载能力
 */
class ConfigWatchService {
public:
    using ConfigChangeCallback = std::function<void(const ::Config& newConfig)>;
    
    explicit ConfigWatchService(const std::string& configPath);
    ~ConfigWatchService();
    
    // 禁止拷贝和移动
    ConfigWatchService(const ConfigWatchService&) = delete;
    ConfigWatchService& operator=(const ConfigWatchService&) = delete;
    ConfigWatchService(ConfigWatchService&&) = delete;
    ConfigWatchService& operator=(ConfigWatchService&&) = delete;
    
    /**
     * 启动文件监控
     * 开始监控配置文件的修改、移动、删除事件
     */
    void start();
    
    /**
     * 停止文件监控
     * 清理inotify资源并停止监控线程
     */
    void stop();
    
    /**
     * 注册配置变化回调
     * @param callback 配置文件变化时的回调函数
     */
    void onConfigChanged(ConfigChangeCallback callback);
    
    /**
     * 检查服务状态
     * @return true if service is running
     */
    bool isRunning() const { return running_.load(); }
    
private:
    void watchFile();
    void handleFileChange();
    bool reloadConfig();
    
    std::string configPath_;
    std::vector<ConfigChangeCallback> callbacks_;
    std::thread watchThread_;
    std::atomic<bool> running_;
    int inotifyFd_;
    int watchDescriptor_;
};

} // namespace base
