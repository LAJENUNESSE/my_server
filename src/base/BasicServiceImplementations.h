/**
 * @brief 最简化服务实现，不依赖外部库
 */

#include "base/ServiceInterfaces.h"
#include <iostream>
#include <sstream>
#include <ctime>
#include <iomanip>
#include <vector>
#include <random>

namespace service {

// ===== 简化认证服务 =====
class BasicAuthService : public IAuthService {
public:
    std::string getServiceName() const override {
        return "BasicAuthService";
    }
    
    AuthResult authenticate(const std::string& username, const std::string& password) override {
        AuthResult result;
        if (username == "admin" && password == "password123") {
            result.success = true;
            result.message = "Authentication successful";
            result.token = generateToken();
            result.userId = "user_001";
            result.expiresIn = 3600;
            
            // 存储token
            activeTokens_[result.token] = UserInfo{
                result.userId, username, username + "@example.com", {"admin"}, {}
            };
        } else {
            result.success = false;
            result.message = "Invalid credentials";
        }
        return result;
    }
    
    std::shared_ptr<UserInfo> validateToken(const std::string& token) override {
        auto it = activeTokens_.find(token);
        if (it != activeTokens_.end()) {
            return std::make_shared<UserInfo>(it->second);
        }
        return nullptr;
    }
    
    bool logout(const std::string& token) override {
        auto it = activeTokens_.find(token);
        if (it != activeTokens_.end()) {
            activeTokens_.erase(it);
            return true;
        }
        return false;
    }
    
    AuthResult refreshToken(const std::string& token) override {
        AuthResult result;
        auto userInfo = validateToken(token);
        if (userInfo) {
            result.success = true;
            result.message = "Token refreshed";
            result.token = generateToken();
            result.userId = userInfo->id;
            result.expiresIn = 3600;
            
            // 删除旧token并添加新token
            logout(token);
            activeTokens_[result.token] = *userInfo;
        } else {
            result.success = false;
            result.message = "Invalid or expired token";
        }
        return result;
    }

private:
    std::unordered_map<std::string, UserInfo> activeTokens_;
    
    std::string generateToken() {
        static std::random_device rd;
        static std::mt19937 gen(rd());
        static std::uniform_int_distribution<> dis(0, 15);
        
        std::string token = "tok_";
        for (int i = 0; i < 32; ++i) {
            int val = dis(gen);
            token += (val < 10) ? ('0' + val) : ('a' + val - 10);
        }
        return token;
    }
};

// ===== 简化日志服务 =====
class BasicLogService : public ILogService {
public:
    std::string getServiceName() const override {
        return "BasicLogService";
    }
    
    void log(LogLevel level, const std::string& message, const std::string& category) override {
        std::string levelStr;
        switch (level) {
            case LogLevel::Debug: levelStr = "DEBUG"; break;
            case LogLevel::Info: levelStr = "INFO"; break;
            case LogLevel::Warning: levelStr = "WARN"; break;
            case LogLevel::Error: levelStr = "ERROR"; break;
            case LogLevel::Critical: levelStr = "CRIT"; break;
        }
        
        auto now = std::time(nullptr);
        std::stringstream ss;
        ss << std::put_time(std::localtime(&now), "%Y-%m-%d %H:%M:%S");
        
        std::string logEntry = "[" + ss.str() + "] [" + levelStr + "] [" + category + "] " + message;
        
        // 输出到控制台
        std::cout << logEntry << std::endl;
        
        // 存储到历史
        logHistory_.push_back(logEntry);
        if (logHistory_.size() > maxHistorySize_) {
            logHistory_.erase(logHistory_.begin());
        }
    }
    
    void logRequest(const HttpRequest& request, const HttpResponse& response,
                   int processingTime) override {
        std::stringstream ss;
        ss << "HTTP " << request.path()
           << " -> " << response.statusCode() 
           << " (" << processingTime << "ms)";
        log(LogLevel::Info, ss.str(), "HTTP");
    }
    
    std::vector<std::string> getLogHistory(size_t maxCount) const {
        if (maxCount >= logHistory_.size()) {
            return logHistory_;
        }
        return std::vector<std::string>(
            logHistory_.end() - maxCount, 
            logHistory_.end()
        );
    }

private:
    LogLevel currentLevel_ = LogLevel::Info;
    std::vector<std::string> logHistory_;
    size_t maxHistorySize_ = 1000;
};

// ===== 简化缓存服务 =====
class BasicCacheService : public ICacheService {
public:
    std::string getServiceName() const override {
        return "BasicCacheService";
    }
    
    bool set(const std::string& key, const std::string& value, int ttlSeconds) override {
        auto expireTime = (ttlSeconds == 0) ? 0 : std::time(nullptr) + ttlSeconds;
        cache_[key] = CacheItem{value, expireTime};
        return true;
    }
    
    std::string get(const std::string& key) override {
        auto it = cache_.find(key);
        if (it != cache_.end()) {
            // 检查是否过期
            if (it->second.expireTime == 0 || std::time(nullptr) < it->second.expireTime) {
                return it->second.value;
            } else {
                // 已过期，删除
                cache_.erase(it);
            }
        }
        return "";
    }
    
    bool remove(const std::string& key) override {
        auto it = cache_.find(key);
        if (it != cache_.end()) {
            cache_.erase(it);
            return true;
        }
        return false;
    }
    
    bool exists(const std::string& key) override {
        return !get(key).empty(); // 利用get方法的过期检查
    }
    
    bool clear() override {
        cache_.clear();
        return true;
    }
    
    std::unordered_map<std::string, std::string> getStats() override {
        // 清理过期项
        auto now = std::time(nullptr);
        for (auto it = cache_.begin(); it != cache_.end();) {
            if (it->second.expireTime != 0 && now >= it->second.expireTime) {
                it = cache_.erase(it);
            } else {
                ++it;
            }
        }
        
        std::unordered_map<std::string, std::string> stats;
        stats["total_keys"] = std::to_string(cache_.size());
        stats["service_name"] = getServiceName();
        return stats;
    }

private:
    struct CacheItem {
        std::string value;
        std::time_t expireTime; // 0表示不过期
    };
    
    std::unordered_map<std::string, CacheItem> cache_;
};

} // namespace service
