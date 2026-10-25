#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <mutex>
#include <optional>
#include <functional>
#include "JwtUtils.h"

namespace base {

/**
 * @brief 用户角色枚举
 */
enum class UserRole {
    Guest,      // 游客
    User,       // 普通用户  
    Admin,      // 管理员
    SuperAdmin  // 超级管理员
};

/**
 * @brief API权限级别
 */
enum class PermissionLevel {
    Public,     // 公开，无需认证
    Protected,  // 需要认证
    Admin,      // 需要管理员权限
    SuperAdmin  // 需要超级管理员权限
};

/**
 * @brief 用户会话信息
 */
struct UserSession {
    std::string userId;
    std::string username;
    UserRole role;
    std::chrono::system_clock::time_point loginTime;
    std::chrono::system_clock::time_point lastActivityTime;
    std::string clientIp;
    std::string userAgent;
    
    bool isExpired(std::chrono::minutes maxIdleTime = std::chrono::minutes(30)) const {
        return std::chrono::system_clock::now() - lastActivityTime > maxIdleTime;
    }
};

/**
 * @brief API端点权限配置
 */
struct EndpointPermission {
    std::string path;
    std::string method;
    PermissionLevel requiredLevel;
    std::unordered_set<UserRole> allowedRoles;
};

/**
 * @brief API密钥信息
 */
struct ApiKey {
    std::string keyId;
    std::string hashedKey;
    std::string name;
    std::unordered_set<std::string> allowedEndpoints;
    std::chrono::system_clock::time_point createdAt;
    std::chrono::system_clock::time_point expiresAt;
    bool isActive;
    
    bool isExpired() const {
        return std::chrono::system_clock::now() > expiresAt;
    }
};

/**
 * @brief 安全服务类
 * 
 * 负责用户认证、授权、会话管理和API密钥管理
 */
class SecurityService {
public:
    /**
     * @brief 认证结果
     */
    enum class AuthResult {
        Success,            // 认证成功
        InvalidCredentials, // 无效凭据
        AccountLocked,      // 账户被锁定
        TokenExpired,       // 令牌过期
        InsufficientPermissions, // 权限不足
        InvalidApiKey,      // 无效API密钥
        RateLimited        // 频率限制
    };

    /**
     * @brief 构造函数
     * @param jwtSecret JWT签名密钥
     */
    explicit SecurityService(const std::string& jwtSecret);

    /**
     * @brief 用户登录认证
     * @param username 用户名
     * @param password 密码
     * @param clientIp 客户端IP
     * @param userAgent 用户代理
     * @return 认证结果和JWT令牌
     */
    std::pair<AuthResult, std::string> authenticateUser(
        const std::string& username,
        const std::string& password,
        const std::string& clientIp = "",
        const std::string& userAgent = ""
    );

    /**
     * @brief 验证JWT令牌
     * @param token JWT令牌
     * @return 认证结果和用户会话信息
     */
    std::pair<AuthResult, std::optional<UserSession>> validateToken(const std::string& token);

    /**
     * @brief 刷新JWT令牌
     * @param token 旧令牌
     * @return 新令牌
     */
    std::string refreshToken(const std::string& token);

    /**
     * @brief 用户登出
     * @param token JWT令牌
     */
    void logout(const std::string& token);

    /**
     * @brief 检查API端点权限
     * @param path API路径
     * @param method HTTP方法
     * @param userRole 用户角色
     * @return 是否有权限
     */
    bool checkEndpointPermission(
        const std::string& path,
        const std::string& method,
        UserRole userRole
    );

    /**
     * @brief 验证API密钥
     * @param apiKey API密钥
     * @param endpoint 请求的端点
     * @return 验证结果
     */
    AuthResult validateApiKey(const std::string& apiKey, const std::string& endpoint);

    /**
     * @brief 生成API密钥
     * @param name 密钥名称
     * @param allowedEndpoints 允许访问的端点
     * @param expirationDays 过期天数
     * @return API密钥ID和密钥值
     */
    std::pair<std::string, std::string> generateApiKey(
        const std::string& name,
        const std::unordered_set<std::string>& allowedEndpoints,
        int expirationDays = 365
    );

    /**
     * @brief 撤销API密钥
     * @param keyId 密钥ID
     */
    void revokeApiKey(const std::string& keyId);

    /**
     * @brief 获取API密钥列表
     * @return API密钥列表（不包含实际密钥值）
     */
    std::vector<ApiKey> listApiKeys() const;

    /**
     * @brief 配置端点权限
     * @param path API路径
     * @param method HTTP方法
     * @param requiredLevel 所需权限级别
     * @param allowedRoles 允许的角色
     */
    void configureEndpointPermission(
        const std::string& path,
        const std::string& method,
        PermissionLevel requiredLevel,
        const std::unordered_set<UserRole>& allowedRoles = {}
    );

    /**
     * @brief 更新用户活动时间
     * @param userId 用户ID
     */
    void updateUserActivity(const std::string& userId);

    /**
     * @brief 清理过期会话
     */
    void cleanupExpiredSessions();

    /**
     * @brief 获取活跃会话数量
     */
    size_t getActiveSessionCount() const;

    /**
     * @brief 获取用户角色字符串表示
     */
    static std::string roleToString(UserRole role);

    /**
     * @brief 从字符串解析用户角色
     */
    static UserRole stringToRole(const std::string& roleStr);

private:
    std::unique_ptr<JwtUtils> jwtUtils_;
    mutable std::mutex sessionsMutex_;
    mutable std::mutex apiKeysMutex_;
    mutable std::mutex endpointsMutex_;
    
    // 活跃会话管理
    std::unordered_map<std::string, UserSession> activeSessions_;
    
    // API密钥管理
    std::unordered_map<std::string, ApiKey> apiKeys_;
    
    // 端点权限配置
    std::unordered_map<std::string, EndpointPermission> endpointPermissions_;
    
    // 登录失败计数（用于防暴力破解）
    std::unordered_map<std::string, std::pair<int, std::chrono::system_clock::time_point>> loginAttempts_;
    mutable std::mutex loginAttemptsMutex_; // 保护 loginAttempts_（HTTP 多线程并发调用）
    
    /**
     * @brief 验证用户凭据（简化实现，实际应查询数据库）
     */
    std::optional<std::pair<std::string, UserRole>> validateCredentials(
        const std::string& username,
        const std::string& password
    );

    /**
     * @brief 检查登录频率限制
     */
    bool checkRateLimit(const std::string& clientIp);

    /**
     * @brief 生成随机字符串
     */
    std::string generateRandomString(size_t length);

    /**
     * @brief 计算字符串哈希值
     */
    std::string hashString(const std::string& input);

    /**
     * @brief 创建端点权限key
     */
    std::string createEndpointKey(const std::string& path, const std::string& method);
};

} // namespace base
