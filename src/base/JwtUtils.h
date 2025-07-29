#pragma once

#include <string>
#include <chrono>
#include <unordered_map>
#include <nlohmann/json.hpp>

namespace base {

/**
 * @brief JWT令牌工具类
 * 
 * 提供JWT令牌的创建、验证、解析功能
 * 支持HS256（HMAC SHA256）签名算法
 */
class JwtUtils {
public:
    /**
     * @brief JWT令牌信息结构体
     */
    struct TokenInfo {
        std::string userId;
        std::string username;
        std::string role;
        std::chrono::system_clock::time_point expiresAt;
        std::chrono::system_clock::time_point issuedAt;
        
        bool isExpired() const {
            return std::chrono::system_clock::now() > expiresAt;
        }
    };

    /**
     * @brief JWT验证结果
     */
    enum class ValidationResult {
        Valid,          // 令牌有效
        Expired,        // 令牌已过期
        InvalidSignature, // 签名无效
        InvalidFormat,   // 格式错误
        InvalidClaims   // 声明无效
    };

    /**
     * @brief 初始化JWT工具
     * @param secretKey 用于签名的密钥
     */
    explicit JwtUtils(const std::string& secretKey);

    /**
     * @brief 生成JWT令牌
     * @param userId 用户ID
     * @param username 用户名
     * @param role 用户角色
     * @param expirationHours 过期时间（小时）
     * @return JWT令牌字符串
     */
    std::string generateToken(
        const std::string& userId,
        const std::string& username, 
        const std::string& role,
        int expirationHours = 24
    );

    /**
     * @brief 验证JWT令牌
     * @param token JWT令牌字符串
     * @return 验证结果
     */
    ValidationResult validateToken(const std::string& token);

    /**
     * @brief 解析JWT令牌获取用户信息
     * @param token JWT令牌字符串
     * @return 令牌信息，验证失败时返回空的optional
     */
    std::optional<TokenInfo> parseToken(const std::string& token);

    /**
     * @brief 刷新JWT令牌
     * @param token 旧的JWT令牌
     * @param newExpirationHours 新的过期时间（小时）
     * @return 新的JWT令牌，如果旧令牌无效则返回空字符串
     */
    std::string refreshToken(const std::string& token, int newExpirationHours = 24);

private:
    std::string secretKey_;

    /**
     * @brief Base64 URL安全编码
     */
    std::string base64UrlEncode(const std::string& input);

    /**
     * @brief Base64 URL安全解码
     */
    std::string base64UrlDecode(const std::string& input);

    /**
     * @brief 使用HMAC SHA256计算签名
     */
    std::string hmacSha256(const std::string& data, const std::string& key);

    /**
     * @brief 创建JWT头部
     */
    std::string createHeader();

    /**
     * @brief 创建JWT载荷
     */
    std::string createPayload(
        const std::string& userId,
        const std::string& username,
        const std::string& role,
        const std::chrono::system_clock::time_point& expiresAt,
        const std::chrono::system_clock::time_point& issuedAt
    );

    /**
     * @brief 解析JWT组件
     */
    bool parseJwtComponents(
        const std::string& token,
        std::string& header,
        std::string& payload,
        std::string& signature
    );
};

} // namespace base
