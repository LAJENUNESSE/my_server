#pragma once

#include "ServiceInterfaces.h"
#include <unordered_map>
#include <random>
#include <chrono>
#include <sstream>
#include <iomanip>

namespace service {

/**
 * @brief 简单的内存认证服务实现
 * 
 * 这是一个演示实现，在生产环境中应该连接到实际的用户数据库
 */
class SimpleAuthService : public IAuthService {
public:
    SimpleAuthService();
    
    // IService接口
    std::string getServiceName() const override { return "SimpleAuthService"; }
    void initialize() override;
    void shutdown() override;
    
    // IAuthService接口
    AuthResult authenticate(const std::string& username, const std::string& password) override;
    std::shared_ptr<UserInfo> validateToken(const std::string& token) override;
    AuthResult refreshToken(const std::string& token) override;
    bool logout(const std::string& token) override;
    
    /**
     * @brief 添加用户（用于测试）
     * @param username 用户名
     * @param password 密码
     * @param email 邮箱
     * @param roles 角色列表
     */
    void addUser(const std::string& username, const std::string& password,
                const std::string& email = "", const std::vector<std::string>& roles = {});

private:
    struct User {
        std::string id;
        std::string username;
        std::string password; // 在实际应用中应该存储hash
        std::string email;
        std::vector<std::string> roles;
        std::unordered_map<std::string, std::string> metadata;
    };
    
    struct TokenInfo {
        std::string userId;
        std::chrono::system_clock::time_point expiresAt;
        bool isValid;
    };
    
    /**
     * @brief 生成token
     * @param userId 用户ID
     * @return token字符串
     */
    std::string generateToken(const std::string& userId);
    
    /**
     * @brief 生成用户ID
     * @return 唯一的用户ID
     */
    std::string generateUserId();
    
    /**
     * @brief 检查token是否过期
     * @param tokenInfo token信息
     * @return 是否过期
     */
    bool isTokenExpired(const TokenInfo& tokenInfo) const;
    
    std::unordered_map<std::string, User> users_;           // username -> User
    std::unordered_map<std::string, User> usersById_;       // userId -> User
    std::unordered_map<std::string, TokenInfo> tokens_;     // token -> TokenInfo
    
    std::mt19937 rng_;
    int tokenExpirationHours_ = 24; // token有效期24小时
    
    mutable std::mutex mutex_;
};

/**
 * @brief 简单的内存日志服务实现
 */
class SimpleLogService : public ILogService {
public:
    SimpleLogService();
    
    // IService接口
    std::string getServiceName() const override { return "SimpleLogService"; }
    void initialize() override;
    void shutdown() override;
    
    // ILogService接口
    void log(LogLevel level, const std::string& message, 
            const std::string& category = "") override;
    void logRequest(const HttpRequest& request, const HttpResponse& response,
                   int processingTime) override;
    
    /**
     * @brief 设置日志级别
     * @param level 最低日志级别
     */
    void setLogLevel(LogLevel level) { logLevel_ = level; }
    
    /**
     * @brief 获取日志历史（用于调试）
     * @param maxEntries 最大条目数
     * @return 日志条目列表
     */
    std::vector<std::string> getLogHistory(int maxEntries = 100) const;

private:
    /**
     * @brief 将日志级别转换为字符串
     */
    std::string logLevelToString(LogLevel level) const;
    
    /**
     * @brief 格式化时间戳
     */
    std::string formatTimestamp() const;
    
    LogLevel logLevel_ = LogLevel::Info;
    std::vector<std::string> logHistory_;
    mutable std::mutex mutex_;
    
    static const int MAX_LOG_HISTORY = 1000; // 最大保存的日志条目数
};

/**
 * @brief 简单的内存缓存服务实现
 */
class SimpleMemoryCacheService : public ICacheService {
public:
    SimpleMemoryCacheService();
    
    // IService接口
    std::string getServiceName() const override { return "SimpleMemoryCacheService"; }
    void initialize() override;
    void shutdown() override;
    
    // ICacheService接口
    bool set(const std::string& key, const std::string& value, int ttlSeconds = 0) override;
    std::string get(const std::string& key) override;
    bool remove(const std::string& key) override;
    bool exists(const std::string& key) override;
    bool clear() override;
    std::unordered_map<std::string, std::string> getStats() override;

private:
    struct CacheEntry {
        std::string value;
        std::chrono::system_clock::time_point expiresAt;
        bool hasExpiration;
    };
    
    /**
     * @brief 清理过期的缓存条目
     */
    void cleanupExpiredEntries();
    
    /**
     * @brief 检查条目是否过期
     */
    bool isExpired(const CacheEntry& entry) const;
    
    std::unordered_map<std::string, CacheEntry> cache_;
    mutable std::mutex mutex_;
    
    // 统计信息
    std::atomic<int> hits_ = 0;
    std::atomic<int> misses_ = 0;
    std::atomic<int> sets_ = 0;
    std::atomic<int> deletes_ = 0;
};

} // namespace service
