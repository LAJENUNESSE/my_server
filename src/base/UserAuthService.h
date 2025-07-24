#pragma once

#include "DatabaseService.h"
#include "CacheService.h"
#include <string>
#include <memory>

namespace base {

/**
 * @brief 用户认证服务接口
 * 
 * 定义用户认证相关的业务逻辑接口
 */
class IUserAuthService {
public:
    virtual ~IUserAuthService() = default;

    /**
     * @brief 验证用户凭证
     * @param username 用户名
     * @param password 密码
     * @return true 如果认证成功
     */
    virtual bool authenticate(const std::string& username, const std::string& password) = 0;

    /**
     * @brief 获取用户信息
     * @param username 用户名
     * @return 用户信息的JSON字符串，如果用户不存在则返回空字符串
     */
    virtual std::string getUserInfo(const std::string& username) = 0;

    /**
     * @brief 创建用户会话
     * @param username 用户名
     * @return 会话令牌
     */
    virtual std::string createSession(const std::string& username) = 0;

    /**
     * @brief 验证会话令牌
     * @param token 会话令牌
     * @return 用户名，如果令牌无效返回空字符串
     */
    virtual std::string validateSession(const std::string& token) = 0;

    /**
     * @brief 销毁用户会话
     * @param token 会话令牌
     * @return true 如果成功销毁
     */
    virtual bool destroySession(const std::string& token) = 0;
};

/**
 * @brief 简单的用户认证服务实现
 * 
 * 这是一个演示实现，实际项目中可能需要连接数据库或其他认证系统
 */
class SimpleUserAuthService : public IUserAuthService {
public:
    SimpleUserAuthService() = default;
    ~SimpleUserAuthService() override = default;

    bool authenticate(const std::string& username, const std::string& password) override;
    std::string getUserInfo(const std::string& username) override;
    std::string createSession(const std::string& username) override;
    std::string validateSession(const std::string& token) override;
    bool destroySession(const std::string& token) override;

private:
    // 这里可以添加缓存、数据库连接等成员变量
};

/**
 * @brief 增强的用户认证服务实现
 * 
 * 使用数据库存储用户信息，使用缓存提升性能
 */
class EnhancedUserAuthService : public IUserAuthService {
public:
    EnhancedUserAuthService(std::shared_ptr<IDatabaseService> dbService,
                           std::shared_ptr<ICacheService> cacheService);
    ~EnhancedUserAuthService() override = default;

    // 禁止拷贝和移动
    EnhancedUserAuthService(const EnhancedUserAuthService&) = delete;
    EnhancedUserAuthService& operator=(const EnhancedUserAuthService&) = delete;
    EnhancedUserAuthService(EnhancedUserAuthService&&) = delete;
    EnhancedUserAuthService& operator=(EnhancedUserAuthService&&) = delete;

    bool authenticate(const std::string& username, const std::string& password) override;
    std::string getUserInfo(const std::string& username) override;
    std::string createSession(const std::string& username) override;
    std::string validateSession(const std::string& token) override;
    bool destroySession(const std::string& token) override;

    /**
     * @brief 创建用户
     * @param username 用户名
     * @param password 密码（将被哈希存储）
     * @param email 邮箱
     * @param role 用户角色
     * @return true 如果创建成功
     */
    bool createUser(const std::string& username, 
                   const std::string& password,
                   const std::string& email = "",
                   const std::string& role = "user");

    /**
     * @brief 更新用户信息
     * @param username 用户名
     * @param userInfo 新的用户信息JSON
     * @return true 如果更新成功
     */
    bool updateUser(const std::string& username, const nlohmann::json& userInfo);

    /**
     * @brief 删除用户
     * @param username 用户名
     * @return true 如果删除成功
     */
    bool deleteUser(const std::string& username);

    /**
     * @brief 初始化数据库表结构
     * @return true 如果初始化成功
     */
    bool initializeDatabase();

private:
    std::shared_ptr<IDatabaseService> databaseService_;
    std::shared_ptr<ICacheService> cacheService_;

    // 缓存TTL配置
    static constexpr int USER_INFO_CACHE_TTL = 3600;      // 1小时
    static constexpr int SESSION_CACHE_TTL = 86400;       // 24小时
    static constexpr int AUTH_FAILURE_CACHE_TTL = 300;    // 5分钟

    /**
     * @brief 生成密码哈希
     * @param password 原始密码
     * @return 哈希后的密码
     */
    std::string hashPassword(const std::string& password);

    /**
     * @brief 验证密码
     * @param password 原始密码
     * @param hash 存储的哈希值
     * @return true 如果密码匹配
     */
    bool verifyPassword(const std::string& password, const std::string& hash);

    /**
     * @brief 生成会话令牌
     * @param username 用户名
     * @return 会话令牌
     */
    std::string generateSessionToken(const std::string& username);

    /**
     * @brief 从数据库加载用户信息
     * @param username 用户名
     * @return 用户信息JSON，如果不存在返回空JSON
     */
    nlohmann::json loadUserFromDatabase(const std::string& username);

    /**
     * @brief 缓存用户信息
     * @param username 用户名
     * @param userInfo 用户信息JSON
     */
    void cacheUserInfo(const std::string& username, const nlohmann::json& userInfo);

    /**
     * @brief 从缓存获取用户信息
     * @param username 用户名
     * @return 用户信息JSON，如果缓存未命中返回空JSON
     */
    nlohmann::json getUserInfoFromCache(const std::string& username);

    /**
     * @brief 记录认证失败
     * @param username 用户名
     * @param reason 失败原因
     */
    void recordAuthFailure(const std::string& username, const std::string& reason);

    /**
     * @brief 检查用户是否被锁定
     * @param username 用户名
     * @return true 如果用户被锁定
     */
    bool isUserLocked(const std::string& username);
};

} // namespace base
