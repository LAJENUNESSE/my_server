#include "SecurityService.h"
#include <random>
#include <sstream>
#include <iomanip>
#include <openssl/sha.h>
#include <openssl/rand.h>
#include "spdlog/spdlog.h"
#include "StructuredLogger.h"

namespace base {

SecurityService::SecurityService(const std::string& jwtSecret) 
    : jwtUtils_(std::make_unique<JwtUtils>(jwtSecret)) {
    
    // 配置默认端点权限
    configureEndpointPermission("/", "GET", PermissionLevel::Public);
    configureEndpointPermission("/health", "GET", PermissionLevel::Public);
    configureEndpointPermission("/ready", "GET", PermissionLevel::Public);
    configureEndpointPermission("/metrics", "GET", PermissionLevel::Protected);
    configureEndpointPermission("/api/login", "POST", PermissionLevel::Public);
    configureEndpointPermission("/api/refresh", "POST", PermissionLevel::Protected);
    configureEndpointPermission("/api/logout", "POST", PermissionLevel::Protected);
    
    spdlog::info("SecurityService initialized with JWT authentication");
}

std::pair<SecurityService::AuthResult, std::string> SecurityService::authenticateUser(
    const std::string& username,
    const std::string& password,
    const std::string& clientIp,
    const std::string& userAgent
) {
    nlohmann::json logFields = {
        {"component", "SecurityService"},
        {"operation", "user_authentication"},
        {"username", username},
        {"client_ip", clientIp}
    };

    // 检查频率限制
    if (!checkRateLimit(clientIp)) {
        StructuredLogger::logWithFields(spdlog::level::warn,
            "Authentication rate limited", logFields);
        return {AuthResult::RateLimited, ""};
    }

    // 验证用户凭据
    auto credentials = validateCredentials(username, password);
    if (!credentials) {
        logFields["result"] = "failed";
        logFields["reason"] = "invalid_credentials";
        StructuredLogger::logWithFields(spdlog::level::warn,
            "Authentication failed", logFields);
        return {AuthResult::InvalidCredentials, ""};
    }

    auto [userId, role] = *credentials;

    // 生成JWT令牌
    std::string token = jwtUtils_->generateToken(
        userId, username, roleToString(role), 24
    );

    // 创建用户会话
    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        UserSession session;
        session.userId = userId;
        session.username = username;
        session.role = role;
        session.loginTime = std::chrono::system_clock::now();
        session.lastActivityTime = session.loginTime;
        session.clientIp = clientIp;
        session.userAgent = userAgent;
        
        activeSessions_[userId] = session;
    }

    logFields["result"] = "success";
    logFields["user_id"] = userId;
    logFields["role"] = roleToString(role);
    StructuredLogger::logWithFields(spdlog::level::info,
        "Authentication successful", logFields);

    return {AuthResult::Success, token};
}

std::pair<SecurityService::AuthResult, std::optional<UserSession>> 
SecurityService::validateToken(const std::string& token) {
    
    auto validationResult = jwtUtils_->validateToken(token);
    
    switch (validationResult) {
        case JwtUtils::ValidationResult::Valid:
            break;
        case JwtUtils::ValidationResult::Expired:
            return {AuthResult::TokenExpired, std::nullopt};
        case JwtUtils::ValidationResult::InvalidSignature:
        case JwtUtils::ValidationResult::InvalidFormat:
        case JwtUtils::ValidationResult::InvalidClaims:
            return {AuthResult::InvalidCredentials, std::nullopt};
    }

    // 解析令牌信息
    auto tokenInfo = jwtUtils_->parseToken(token);
    if (!tokenInfo) {
        return {AuthResult::InvalidCredentials, std::nullopt};
    }

    // 检查会话是否存在且有效
    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        auto it = activeSessions_.find(tokenInfo->userId);
        if (it != activeSessions_.end()) {
            auto& session = it->second;
            if (!session.isExpired()) {
                // 更新最后活动时间
                session.lastActivityTime = std::chrono::system_clock::now();
                return {AuthResult::Success, session};
            } else {
                // 移除过期会话
                activeSessions_.erase(it);
            }
        }
    }

    return {AuthResult::TokenExpired, std::nullopt};
}

std::string SecurityService::refreshToken(const std::string& token) {
    auto [result, session] = validateToken(token);
    if (result != AuthResult::Success || !session) {
        return "";
    }

    return jwtUtils_->refreshToken(token, 24);
}

void SecurityService::logout(const std::string& token) {
    auto tokenInfo = jwtUtils_->parseToken(token);
    if (tokenInfo) {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        activeSessions_.erase(tokenInfo->userId);
        
        nlohmann::json logFields = {
            {"component", "SecurityService"},
            {"operation", "user_logout"},
            {"user_id", tokenInfo->userId},
            {"username", tokenInfo->username}
        };
        StructuredLogger::logWithFields(spdlog::level::info,
            "User logged out", logFields);
    }
}

bool SecurityService::checkEndpointPermission(
    const std::string& path,
    const std::string& method,
    UserRole userRole
) {
    std::lock_guard<std::mutex> lock(endpointsMutex_);
    
    auto key = createEndpointKey(path, method);
    auto it = endpointPermissions_.find(key);
    
    if (it == endpointPermissions_.end()) {
        // 默认需要认证
        return userRole != UserRole::Guest;
    }

    const auto& permission = it->second;
    
    // 检查权限级别
    switch (permission.requiredLevel) {
        case PermissionLevel::Public:
            return true;
        case PermissionLevel::Protected:
            return userRole != UserRole::Guest;
        case PermissionLevel::Admin:
            return userRole == UserRole::Admin || userRole == UserRole::SuperAdmin;
        case PermissionLevel::SuperAdmin:
            return userRole == UserRole::SuperAdmin;
    }

    // 检查特定角色权限
    if (!permission.allowedRoles.empty()) {
        return permission.allowedRoles.count(userRole) > 0;
    }

    return false;
}

SecurityService::AuthResult SecurityService::validateApiKey(
    const std::string& apiKey, 
    const std::string& endpoint
) {
    std::lock_guard<std::mutex> lock(apiKeysMutex_);
    
    std::string hashedKey = hashString(apiKey);
    
    for (const auto& [keyId, keyInfo] : apiKeys_) {
        if (keyInfo.hashedKey == hashedKey && keyInfo.isActive) {
            if (keyInfo.isExpired()) {
                return AuthResult::TokenExpired;
            }
            
            if (keyInfo.allowedEndpoints.empty() || 
                keyInfo.allowedEndpoints.count(endpoint) > 0) {
                return AuthResult::Success;
            }
            
            return AuthResult::InsufficientPermissions;
        }
    }
    
    return AuthResult::InvalidApiKey;
}

std::pair<std::string, std::string> SecurityService::generateApiKey(
    const std::string& name,
    const std::unordered_set<std::string>& allowedEndpoints,
    int expirationDays
) {
    std::string keyId = generateRandomString(16);
    std::string keyValue = generateRandomString(32);
    std::string hashedKey = hashString(keyValue);
    
    ApiKey apiKey;
    apiKey.keyId = keyId;
    apiKey.hashedKey = hashedKey;
    apiKey.name = name;
    apiKey.allowedEndpoints = allowedEndpoints;
    apiKey.createdAt = std::chrono::system_clock::now();
    apiKey.expiresAt = apiKey.createdAt + std::chrono::hours(24 * expirationDays);
    apiKey.isActive = true;
    
    {
        std::lock_guard<std::mutex> lock(apiKeysMutex_);
        apiKeys_[keyId] = apiKey;
    }
    
    nlohmann::json logFields = {
        {"component", "SecurityService"},
        {"operation", "api_key_generated"},
        {"key_id", keyId},
        {"name", name}
    };
    StructuredLogger::logWithFields(spdlog::level::info,
        "API key generated", logFields);
    
    return {keyId, keyValue};
}

void SecurityService::revokeApiKey(const std::string& keyId) {
    std::lock_guard<std::mutex> lock(apiKeysMutex_);
    auto it = apiKeys_.find(keyId);
    if (it != apiKeys_.end()) {
        it->second.isActive = false;
        
        nlohmann::json logFields = {
            {"component", "SecurityService"},
            {"operation", "api_key_revoked"},
            {"key_id", keyId}
        };
        StructuredLogger::logWithFields(spdlog::level::info,
            "API key revoked", logFields);
    }
}

std::vector<base::ApiKey> SecurityService::listApiKeys() const {
    std::lock_guard<std::mutex> lock(apiKeysMutex_);
    std::vector<base::ApiKey> result;
    
    for (const auto& [keyId, apiKey] : apiKeys_) {
        result.push_back(apiKey);
    }
    
    return result;
}

void SecurityService::configureEndpointPermission(
    const std::string& path,
    const std::string& method,
    PermissionLevel requiredLevel,
    const std::unordered_set<UserRole>& allowedRoles
) {
    std::lock_guard<std::mutex> lock(endpointsMutex_);
    
    auto key = createEndpointKey(path, method);
    EndpointPermission permission;
    permission.path = path;
    permission.method = method;
    permission.requiredLevel = requiredLevel;
    permission.allowedRoles = allowedRoles;
    
    endpointPermissions_[key] = permission;
}

void SecurityService::updateUserActivity(const std::string& userId) {
    std::lock_guard<std::mutex> lock(sessionsMutex_);
    auto it = activeSessions_.find(userId);
    if (it != activeSessions_.end()) {
        it->second.lastActivityTime = std::chrono::system_clock::now();
    }
}

void SecurityService::cleanupExpiredSessions() {
    std::lock_guard<std::mutex> lock(sessionsMutex_);
    
    auto it = activeSessions_.begin();
    while (it != activeSessions_.end()) {
        if (it->second.isExpired()) {
            it = activeSessions_.erase(it);
        } else {
            ++it;
        }
    }
}

size_t SecurityService::getActiveSessionCount() const {
    std::lock_guard<std::mutex> lock(sessionsMutex_);
    return activeSessions_.size();
}

std::string SecurityService::roleToString(UserRole role) {
    switch (role) {
        case UserRole::Guest: return "guest";
        case UserRole::User: return "user";
        case UserRole::Admin: return "admin";
        case UserRole::SuperAdmin: return "superadmin";
        default: return "unknown";
    }
}

UserRole SecurityService::stringToRole(const std::string& roleStr) {
    if (roleStr == "guest") return UserRole::Guest;
    if (roleStr == "user") return UserRole::User;
    if (roleStr == "admin") return UserRole::Admin;
    if (roleStr == "superadmin") return UserRole::SuperAdmin;
    return UserRole::Guest;
}

std::optional<std::pair<std::string, UserRole>> SecurityService::validateCredentials(
    const std::string& username,
    const std::string& password
) {
    // 简化的用户验证实现（实际应该查询数据库）
    static const std::unordered_map<std::string, std::pair<std::string, UserRole>> users = {
        {"admin", {"admin123", UserRole::Admin}},
        {"user", {"user123", UserRole::User}},
        {"guest", {"guest123", UserRole::Guest}},
        {"superadmin", {"super123", UserRole::SuperAdmin}}
    };
    
    auto it = users.find(username);
    if (it != users.end() && it->second.first == password) {
        return std::make_pair(username + "_id", it->second.second);
    }
    
    return std::nullopt;
}

bool SecurityService::checkRateLimit(const std::string& clientIp) {
    const int maxAttempts = 5;
    const auto windowTime = std::chrono::minutes(15);

    auto now = std::chrono::system_clock::now();

    // loginAttempts_ 会被多个 HTTP 工作线程并发读写，必须持锁
    std::lock_guard<std::mutex> lock(loginAttemptsMutex_);
    auto& [attempts, lastAttempt] = loginAttempts_[clientIp];
    
    if (now - lastAttempt > windowTime) {
        attempts = 1;
        lastAttempt = now;
        return true;
    }
    
    if (attempts >= maxAttempts) {
        return false;
    }
    
    attempts++;
    lastAttempt = now;
    return true;
}

std::string SecurityService::generateRandomString(size_t length) {
    const std::string chars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, chars.size() - 1);
    
    std::string result;
    result.reserve(length);
    for (size_t i = 0; i < length; ++i) {
        result += chars[dis(gen)];
    }
    
    return result;
}

std::string SecurityService::hashString(const std::string& input) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(input.c_str()), input.length(), hash);
    
    std::stringstream ss;
    for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i) {
        ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(hash[i]);
    }
    
    return ss.str();
}

std::string SecurityService::createEndpointKey(const std::string& path, const std::string& method) {
    return method + ":" + path;
}

} // namespace base
