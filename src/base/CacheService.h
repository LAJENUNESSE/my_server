#pragma once

#include "Config.h"
#include "StructuredLogger.h"
#include <sw/redis++/redis++.h>
#include <memory>
#include <string>
#include <chrono>
#include <mutex>
#include <optional>
#include <functional>
#include <vector>

namespace base {

/**
 * @brief Redis缓存服务接口
 */
class ICacheService {
public:
    virtual ~ICacheService() = default;

    /**
     * @brief 设置缓存值
     * @param key 缓存键
     * @param value 缓存值
     * @param ttlSeconds 过期时间（秒），0表示不过期
     * @return true if successful
     */
    virtual bool set(const std::string& key, const std::string& value, int ttlSeconds = 0) = 0;

    /**
     * @brief 获取缓存值
     * @param key 缓存键
     * @return 缓存值，如果不存在返回空optional
     */
    virtual std::optional<std::string> get(const std::string& key) = 0;

    /**
     * @brief 删除缓存
     * @param key 缓存键
     * @return true if key existed and was deleted
     */
    virtual bool del(const std::string& key) = 0;

    /**
     * @brief 检查键是否存在
     * @param key 缓存键
     * @return true if key exists
     */
    virtual bool exists(const std::string& key) = 0;

    /**
     * @brief 设置键的过期时间
     * @param key 缓存键
     * @param ttlSeconds 过期时间（秒）
     * @return true if successful
     */
    virtual bool expire(const std::string& key, int ttlSeconds) = 0;

    /**
     * @brief 获取服务状态
     * @return 服务状态信息
     */
    virtual nlohmann::json getStatus() = 0;

    /**
     * @brief 清空所有缓存（谨慎使用）
     * @return true if successful
     */
    virtual bool flushAll() = 0;

    /**
     * @brief 发布消息到Redis频道 (Phase 7)
     * @param channel 频道名称
     * @param message 消息内容
     * @return 接收到消息的订阅者数量，失败返回-1
     */
    virtual long publish(const std::string& channel, const std::string& message) = 0;

    /**
     * @brief 订阅Redis频道 (Phase 7)
     * @param channels 要订阅的频道列表
     * @param callback 消息回调函数
     * @return true if successful
     */
    virtual bool subscribe(const std::vector<std::string>& channels, 
                          std::function<void(const std::string&, const std::string&)> callback) = 0;
};

/**
 * @brief Redis缓存服务实现
 */
class RedisCacheService : public ICacheService {
public:
    explicit RedisCacheService(const ::Config& config);
    ~RedisCacheService() = default;

    // 禁止拷贝和移动
    RedisCacheService(const RedisCacheService&) = delete;
    RedisCacheService& operator=(const RedisCacheService&) = delete;
    RedisCacheService(RedisCacheService&&) = delete;
    RedisCacheService& operator=(RedisCacheService&&) = delete;

    bool set(const std::string& key, const std::string& value, int ttlSeconds = 0) override;
    std::optional<std::string> get(const std::string& key) override;
    bool del(const std::string& key) override;
    bool exists(const std::string& key) override;
    bool expire(const std::string& key, int ttlSeconds) override;
    nlohmann::json getStatus() override;
    bool flushAll() override;
    
    // Phase 7: Redis发布/订阅支持
    long publish(const std::string& channel, const std::string& message) override;
    bool subscribe(const std::vector<std::string>& channels, 
                  std::function<void(const std::string&, const std::string&)> callback) override;

    /**
     * @brief 批量设置缓存
     * @param keyValues 键值对映射
     * @return 成功设置的键数量
     */
    int mset(const std::unordered_map<std::string, std::string>& keyValues);

    /**
     * @brief 批量获取缓存
     * @param keys 键列表
     * @return 键值对映射，不存在的键不会包含在结果中
     */
    std::unordered_map<std::string, std::string> mget(const std::vector<std::string>& keys);

    /**
     * @brief 原子性递增
     * @param key 缓存键
     * @param delta 递增值，默认为1
     * @return 递增后的值
     */
    long long incr(const std::string& key, long long delta = 1);

    /**
     * @brief 获取键的剩余过期时间
     * @param key 缓存键
     * @return 剩余过期时间（秒），-1表示永不过期，-2表示键不存在
     */
    long long ttl(const std::string& key);

private:
    std::unique_ptr<sw::redis::Redis> redis_;
    std::string connectionString_;
    mutable std::mutex redisMutex_;
    
    // 连接配置
    std::string host_;
    int port_;
    std::string password_;
    int database_;
    int connectionTimeout_;
    
    // Phase 7: 发布/订阅支持
    std::unique_ptr<sw::redis::Subscriber> subscriber_;
    mutable std::mutex subscriberMutex_;

    /**
     * @brief 检查Redis连接是否有效
     * @return true if connection is valid
     */
    bool isConnected();

    /**
     * @brief 重新连接Redis
     * @return true if reconnection successful
     */
    bool reconnect();

    /**
     * @brief 执行Redis操作的包装器，自动处理重连
     * @param operation 要执行的操作
     * @return 操作结果
     */
    template<typename T>
    T executeWithRetry(std::function<T()> operation);
};

/**
 * @brief 内存缓存服务实现（用于测试或Redis不可用时的fallback）
 */
class MemoryCacheService : public ICacheService {
public:
    MemoryCacheService() = default;
    ~MemoryCacheService() = default;

    bool set(const std::string& key, const std::string& value, int ttlSeconds = 0) override;
    std::optional<std::string> get(const std::string& key) override;
    bool del(const std::string& key) override;
    bool exists(const std::string& key) override;
    bool expire(const std::string& key, int ttlSeconds) override;
    nlohmann::json getStatus() override;
    bool flushAll() override;
    
    // Phase 7: Redis发布/订阅（内存缓存不支持，返回错误）
    long publish(const std::string& channel, const std::string& message) override;
    bool subscribe(const std::vector<std::string>& channels, 
                  std::function<void(const std::string&, const std::string&)> callback) override;

private:
    struct CacheEntry {
        std::string value;
        std::chrono::steady_clock::time_point expiryTime;
        bool hasExpiry;
        
        // 默认构造函数
        CacheEntry() : hasExpiry(false) {}
        
        CacheEntry(const std::string& val, int ttlSeconds = 0)
            : value(val), hasExpiry(ttlSeconds > 0) {
            if (hasExpiry) {
                expiryTime = std::chrono::steady_clock::now() + std::chrono::seconds(ttlSeconds);
            }
        }
        
        bool isExpired() const {
            return hasExpiry && std::chrono::steady_clock::now() > expiryTime;
        }
    };

    mutable std::mutex cacheMutex_;
    std::unordered_map<std::string, CacheEntry> cache_;

    /**
     * @brief 清理过期的缓存项
     */
    void cleanupExpired();
};

} // namespace base
