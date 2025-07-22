#include "ServiceImplementations.h"
#include <spdlog/spdlog.h>
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace service {

// =============================================================================
// SimpleAuthService 实现
// =============================================================================

SimpleAuthService::SimpleAuthService() 
    : rng_(std::chrono::steady_clock::now().time_since_epoch().count()) {
    // 添加一些默认用户用于测试
    addUser("admin", "password123", "admin@example.com", {"admin", "user"});
    addUser("user", "password456", "user@example.com", {"user"});
    addUser("guest", "guest123", "guest@example.com", {"guest"});
}

void SimpleAuthService::initialize() {
    spdlog::info("SimpleAuthService initialized with {} users", users_.size());
}

void SimpleAuthService::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    tokens_.clear();
    spdlog::info("SimpleAuthService shutdown");
}

SimpleAuthService::AuthResult SimpleAuthService::authenticate(
    const std::string& username, const std::string& password) {
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = users_.find(username);
    if (it == users_.end()) {
        return {false, "User not found", "", "", 0};
    }
    
    const User& user = it->second;
    if (user.password != password) {
        return {false, "Invalid password", "", "", 0};
    }
    
    // 生成token
    std::string token = generateToken(user.id);
    
    // 存储token信息
    TokenInfo tokenInfo;
    tokenInfo.userId = user.id;
    tokenInfo.expiresAt = std::chrono::system_clock::now() + 
                         std::chrono::hours(tokenExpirationHours_);
    tokenInfo.isValid = true;
    
    tokens_[token] = tokenInfo;
    
    return {
        true, 
        "Authentication successful", 
        token, 
        user.id, 
        tokenExpirationHours_ * 3600
    };
}

std::shared_ptr<SimpleAuthService::UserInfo> SimpleAuthService::validateToken(
    const std::string& token) {
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto tokenIt = tokens_.find(token);
    if (tokenIt == tokens_.end()) {
        return nullptr;
    }
    
    const TokenInfo& tokenInfo = tokenIt->second;
    if (!tokenInfo.isValid || isTokenExpired(tokenInfo)) {
        tokens_.erase(tokenIt); // 清理无效token
        return nullptr;
    }
    
    auto userIt = usersById_.find(tokenInfo.userId);
    if (userIt == usersById_.end()) {
        return nullptr;
    }
    
    const User& user = userIt->second;
    auto userInfo = std::make_shared<UserInfo>();
    userInfo->id = user.id;
    userInfo->username = user.username;
    userInfo->email = user.email;
    userInfo->roles = user.roles;
    userInfo->metadata = user.metadata;
    
    return userInfo;
}

SimpleAuthService::AuthResult SimpleAuthService::refreshToken(const std::string& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto tokenIt = tokens_.find(token);
    if (tokenIt == tokens_.end()) {
        return {false, "Invalid token", "", "", 0};
    }
    
    const TokenInfo& oldTokenInfo = tokenIt->second;
    if (!oldTokenInfo.isValid) {
        return {false, "Token is invalid", "", "", 0};
    }
    
    // 检查token是否快要过期（在过期前1小时内可以刷新）
    auto now = std::chrono::system_clock::now();
    auto timeUntilExpiry = oldTokenInfo.expiresAt - now;
    if (timeUntilExpiry > std::chrono::hours(1)) {
        return {false, "Token is still valid, no need to refresh", "", "", 0};
    }
    
    // 生成新token
    std::string newToken = generateToken(oldTokenInfo.userId);
    
    // 创建新token信息
    TokenInfo newTokenInfo;
    newTokenInfo.userId = oldTokenInfo.userId;
    newTokenInfo.expiresAt = now + std::chrono::hours(tokenExpirationHours_);
    newTokenInfo.isValid = true;
    
    // 存储新token，删除旧token
    tokens_[newToken] = newTokenInfo;
    tokens_.erase(tokenIt);
    
    return {
        true, 
        "Token refreshed successfully", 
        newToken, 
        oldTokenInfo.userId, 
        tokenExpirationHours_ * 3600
    };
}

bool SimpleAuthService::logout(const std::string& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = tokens_.find(token);
    if (it == tokens_.end()) {
        return false;
    }
    
    tokens_.erase(it);
    return true;
}

void SimpleAuthService::addUser(const std::string& username, const std::string& password,
                               const std::string& email, const std::vector<std::string>& roles) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    User user;
    user.id = generateUserId();
    user.username = username;
    user.password = password;
    user.email = email;
    user.roles = roles;
    
    users_[username] = user;
    usersById_[user.id] = user;
}

std::string SimpleAuthService::generateToken(const std::string& userId) {
    // 生成一个简单的token（在生产环境中应该使用JWT或其他安全方案）
    std::stringstream ss;
    ss << "token_" << userId << "_" << rng_() << "_" 
       << std::chrono::duration_cast<std::chrono::milliseconds>(
           std::chrono::system_clock::now().time_since_epoch()).count();
    return ss.str();
}

std::string SimpleAuthService::generateUserId() {
    std::stringstream ss;
    ss << "user_" << rng_() << "_" 
       << std::chrono::duration_cast<std::chrono::milliseconds>(
           std::chrono::system_clock::now().time_since_epoch()).count();
    return ss.str();
}

bool SimpleAuthService::isTokenExpired(const TokenInfo& tokenInfo) const {
    return std::chrono::system_clock::now() >= tokenInfo.expiresAt;
}

// =============================================================================
// SimpleLogService 实现
// =============================================================================

SimpleLogService::SimpleLogService() {
    logHistory_.reserve(MAX_LOG_HISTORY);
}

void SimpleLogService::initialize() {
    log(LogLevel::Info, "SimpleLogService initialized", "System");
}

void SimpleLogService::shutdown() {
    log(LogLevel::Info, "SimpleLogService shutdown", "System");
}

void SimpleLogService::log(LogLevel level, const std::string& message, 
                          const std::string& category) {
    if (level < logLevel_) {
        return; // 低于设定级别的日志不记录
    }
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::stringstream ss;
    ss << "[" << formatTimestamp() << "] "
       << "[" << logLevelToString(level) << "] ";
    
    if (!category.empty()) {
        ss << "[" << category << "] ";
    }
    
    ss << message;
    
    std::string logEntry = ss.str();
    
    // 添加到历史记录
    if (logHistory_.size() >= MAX_LOG_HISTORY) {
        logHistory_.erase(logHistory_.begin());
    }
    logHistory_.push_back(logEntry);
    
    // 同时输出到spdlog
    switch (level) {
        case LogLevel::Trace:
        case LogLevel::Debug:
            spdlog::debug(logEntry);
            break;
        case LogLevel::Info:
            spdlog::info(logEntry);
            break;
        case LogLevel::Warning:
            spdlog::warn(logEntry);
            break;
        case LogLevel::Error:
            spdlog::error(logEntry);
            break;
        case LogLevel::Critical:
            spdlog::critical(logEntry);
            break;
    }
}

void SimpleLogService::logRequest(const HttpRequest& request, const HttpResponse& response,
                                 int processingTime) {
    std::stringstream ss;
    ss << "HTTP Request - Method: " << static_cast<int>(request.method())
       << ", Path: " << request.path()
       << ", Status: " << static_cast<int>(response.statusCode())
       << ", Time: " << processingTime << "ms";
    
    log(LogLevel::Info, ss.str(), "HTTP");
}

std::vector<std::string> SimpleLogService::getLogHistory(int maxEntries) const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (maxEntries <= 0 || maxEntries >= static_cast<int>(logHistory_.size())) {
        return logHistory_;
    }
    
    return std::vector<std::string>(
        logHistory_.end() - maxEntries, 
        logHistory_.end()
    );
}

std::string SimpleLogService::logLevelToString(LogLevel level) const {
    switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO";
        case LogLevel::Warning: return "WARN";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Critical: return "CRITICAL";
        default: return "UNKNOWN";
    }
}

std::string SimpleLogService::formatTimestamp() const {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    
    std::stringstream ss;
    ss << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S");
    ss << '.' << std::setfill('0') << std::setw(3) << ms.count();
    return ss.str();
}

// =============================================================================
// SimpleMemoryCacheService 实现
// =============================================================================

SimpleMemoryCacheService::SimpleMemoryCacheService() {}

void SimpleMemoryCacheService::initialize() {
    spdlog::info("SimpleMemoryCacheService initialized");
}

void SimpleMemoryCacheService::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    spdlog::info("SimpleMemoryCacheService shutdown");
}

bool SimpleMemoryCacheService::set(const std::string& key, const std::string& value, 
                                  int ttlSeconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    CacheEntry entry;
    entry.value = value;
    entry.hasExpiration = (ttlSeconds > 0);
    if (entry.hasExpiration) {
        entry.expiresAt = std::chrono::system_clock::now() + 
                         std::chrono::seconds(ttlSeconds);
    }
    
    cache_[key] = entry;
    sets_++;
    
    // 定期清理过期条目
    if (sets_ % 100 == 0) {
        cleanupExpiredEntries();
    }
    
    return true;
}

std::string SimpleMemoryCacheService::get(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        misses_++;
        return "";
    }
    
    const CacheEntry& entry = it->second;
    if (isExpired(entry)) {
        cache_.erase(it);
        misses_++;
        return "";
    }
    
    hits_++;
    return entry.value;
}

bool SimpleMemoryCacheService::remove(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        return false;
    }
    
    cache_.erase(it);
    deletes_++;
    return true;
}

bool SimpleMemoryCacheService::exists(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        return false;
    }
    
    const CacheEntry& entry = it->second;
    if (isExpired(entry)) {
        cache_.erase(it);
        return false;
    }
    
    return true;
}

bool SimpleMemoryCacheService::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    return true;
}

std::unordered_map<std::string, std::string> SimpleMemoryCacheService::getStats() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::unordered_map<std::string, std::string> stats;
    stats["total_keys"] = std::to_string(cache_.size());
    stats["hits"] = std::to_string(hits_.load());
    stats["misses"] = std::to_string(misses_.load());
    stats["sets"] = std::to_string(sets_.load());
    stats["deletes"] = std::to_string(deletes_.load());
    
    int totalRequests = hits_ + misses_;
    if (totalRequests > 0) {
        double hitRate = static_cast<double>(hits_) / totalRequests * 100.0;
        stats["hit_rate"] = std::to_string(hitRate) + "%";
    } else {
        stats["hit_rate"] = "0%";
    }
    
    return stats;
}

void SimpleMemoryCacheService::cleanupExpiredEntries() {
    auto it = cache_.begin();
    while (it != cache_.end()) {
        if (isExpired(it->second)) {
            it = cache_.erase(it);
        } else {
            ++it;
        }
    }
}

bool SimpleMemoryCacheService::isExpired(const CacheEntry& entry) const {
    if (!entry.hasExpiration) {
        return false;
    }
    return std::chrono::system_clock::now() >= entry.expiresAt;
}

} // namespace service
