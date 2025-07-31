#include "CacheService.h"
#include "StructuredLogger.h"
#include "TraceContext.h"
#include <sstream>

namespace base {

// =================================================================
// RedisCacheService Implementation
// =================================================================

RedisCacheService::RedisCacheService(const ::Config& config) {
    auto redisConfig = config.getRedisConfig();
    
    host_ = redisConfig.value("host", "localhost");
    port_ = redisConfig.value("port", 6379);
    password_ = redisConfig.value("password", "");
    database_ = redisConfig.value("database", 0);
    connectionTimeout_ = redisConfig.value("connection_timeout", 10);

    // 构建连接选项
    sw::redis::ConnectionOptions connectionOpts;
    connectionOpts.host = host_;
    connectionOpts.port = port_;
    connectionOpts.password = password_;
    connectionOpts.db = database_;
    connectionOpts.connect_timeout = std::chrono::seconds(connectionTimeout_);
    connectionOpts.socket_timeout = std::chrono::seconds(5);

    // 构建连接池选项
    sw::redis::ConnectionPoolOptions poolOpts;
    poolOpts.size = redisConfig.value("pool_size", 8);

    try {
        redis_ = std::make_unique<sw::redis::Redis>(connectionOpts, poolOpts);
        
        // 测试连接
        redis_->ping();
        
        std::ostringstream connStr;
        connStr << host_ << ":" << port_ << "/" << database_;
        connectionString_ = connStr.str();

        subscriber_ = nullptr; // 初始化subscriber指针
        // subscriberMutex_在类定义中声明
        
        LOG_INFO_JSON("RedisCacheService initialized successfully", {
            {"host", host_},
            {"port", port_},
            {"database", database_},
            {"pool_size", poolOpts.size},
            {"component", "RedisCacheService"}
        });
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to initialize RedisCacheService", {
            {"error", e.what()},
            {"host", host_},
            {"port", port_},
            {"database", database_},
            {"component", "RedisCacheService"}
        });
        throw;
    }
}

bool RedisCacheService::set(const std::string& key, const std::string& value, int ttlSeconds) {
    auto traceId = TraceContext::getTraceId();
    
    try {
        if (ttlSeconds > 0) {
            redis_->setex(key, ttlSeconds, value);
        } else {
            redis_->set(key, value);
        }
        
        nlohmann::json logFields = {
            {"key", key},
            {"value_length", value.length()},
            {"ttl_seconds", ttlSeconds},
            {"trace_id", traceId},
            {"component", "RedisCacheService"}
        };
        LOG_DEBUG_JSON("Cache set operation successful", logFields);
        
        return true;
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"key", key},
            {"error", e.what()},
            {"trace_id", traceId},
            {"component", "RedisCacheService"}
        };
        LOG_ERROR_JSON("Cache set operation failed", errorFields);
        return false;
    }
}

std::optional<std::string> RedisCacheService::get(const std::string& key) {
    auto traceId = TraceContext::getTraceId();
    
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        
        auto result = redis_->get(key);
        
        if (result) {
            nlohmann::json hitFields = {
                {"key", key},
                {"value_length", result->length()},
                {"trace_id", traceId},
                {"component", "RedisCacheService"}
            };
            LOG_DEBUG_JSON("Cache get operation successful", hitFields);
            return *result;
        } else {
            nlohmann::json missFields = {
                {"key", key},
                {"trace_id", traceId},
                {"component", "RedisCacheService"}
            };
            LOG_DEBUG_JSON("Cache miss", missFields);
            return std::nullopt;
        }
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"key", key},
            {"error", e.what()},
            {"trace_id", traceId},
            {"component", "RedisCacheService"}
        };
        LOG_ERROR_JSON("Cache get operation failed", errorFields);
        return std::nullopt;
    }
}

bool RedisCacheService::del(const std::string& key) {
    auto traceId = TraceContext::getTraceId();
    
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        
        long long deleted = redis_->del(key);
        
        nlohmann::json delFields = {
            {"key", key},
            {"deleted", deleted > 0},
            {"trace_id", traceId},
            {"component", "RedisCacheService"}
        };
        LOG_DEBUG_JSON("Cache delete operation completed", delFields);
        
        return deleted > 0;
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"key", key},
            {"error", e.what()},
            {"trace_id", traceId},
            {"component", "RedisCacheService"}
        };
        LOG_ERROR_JSON("Cache delete operation failed", errorFields);
        return false;
    }
}

bool RedisCacheService::exists(const std::string& key) {
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        return redis_->exists(key) > 0;
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Cache exists check failed", {
            {"key", key},
            {"error", e.what()},
            {"component", "RedisCacheService"}
        });
        return false;
    }
}

bool RedisCacheService::expire(const std::string& key, int ttlSeconds) {
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        return redis_->expire(key, std::chrono::seconds(ttlSeconds));
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Cache expire operation failed", {
            {"key", key},
            {"ttl_seconds", ttlSeconds},
            {"error", e.what()},
            {"component", "RedisCacheService"}
        });
        return false;
    }
}

nlohmann::json RedisCacheService::getStatus() {
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        
        // 简化的状态检查 - 只检查连接是否正常
        redis_->ping();
        
        return nlohmann::json{
            {"service", "RedisCacheService"},
            {"connection_string", connectionString_},
            {"status", "connected"},
            {"redis_info", {
                {"ping", "ok"}
            }}
        };
    } catch (const std::exception& e) {
        return nlohmann::json{
            {"service", "RedisCacheService"},
            {"connection_string", connectionString_},
            {"status", "error"},
            {"error", e.what()}
        };
    }
}

bool RedisCacheService::flushAll() {
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        redis_->flushall();
        
        LOG_WARN_JSON("Cache flush all operation executed", {
            {"component", "RedisCacheService"}
        });
        
        return true;
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Cache flush all operation failed", {
            {"error", e.what()},
            {"component", "RedisCacheService"}
        });
        return false;
    }
}

// Phase 7: Redis发布/订阅实现
long RedisCacheService::publish(const std::string& channel, const std::string& message) {
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        long subscriberCount = redis_->publish(channel, message);
        
        LOG_DEBUG_JSON("Message published to Redis channel", {
            {"component", "RedisCacheService"},
            {"channel", channel},
            {"message_size", message.size()},
            {"subscriber_count", subscriberCount}
        });
        
        return subscriberCount;
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to publish message to Redis channel", {
            {"error", e.what()},
            {"component", "RedisCacheService"},
            {"channel", channel}
        });
        return -1;
    }
}

bool RedisCacheService::subscribe(const std::vector<std::string>& channels, 
                                 std::function<void(const std::string&, const std::string&)> callback) {
    try {
        std::lock_guard<std::mutex> lock(subscriberMutex_);
        if (!subscriber_) {
            subscriber_ = std::make_unique<sw::redis::Subscriber>(redis_->subscriber());
        }

        // 设置消息回调
        subscriber_->on_message([callback](std::string channel, std::string message) {
            callback(channel, message);
        });

        // 订阅频道
        for (const auto& channel : channels) {
            subscriber_->subscribe(channel);

            LOG_INFO_JSON("Subscribed to Redis channel", {
                {"component", "RedisCacheService"},
                {"channel", channel}
            });
        }

        // 开始消费消息（这是一个阻塞操作）
        subscriber_->consume();

        return true;
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to subscribe to Redis channels", {
            {"error", e.what()},
            {"component", "RedisCacheService"}
        });
        return false;
    }
}

int RedisCacheService::mset(const std::unordered_map<std::string, std::string>& keyValues) {
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        
        redis_->mset(keyValues.begin(), keyValues.end());
        
        LOG_DEBUG_JSON("Cache batch set operation successful", {
            {"keys_count", keyValues.size()},
            {"component", "RedisCacheService"}
        });
        
        return keyValues.size();
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Cache batch set operation failed", {
            {"keys_count", keyValues.size()},
            {"error", e.what()},
            {"component", "RedisCacheService"}
        });
        return 0;
    }
}

std::unordered_map<std::string, std::string> RedisCacheService::mget(const std::vector<std::string>& keys) {
    std::unordered_map<std::string, std::string> result;
    
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        
        std::vector<sw::redis::OptionalString> values;
        redis_->mget(keys.begin(), keys.end(), std::back_inserter(values));
        
        for (size_t i = 0; i < keys.size() && i < values.size(); ++i) {
            if (values[i]) {
                result[keys[i]] = *values[i];
            }
        }
        
        LOG_DEBUG_JSON("Cache batch get operation successful", {
            {"requested_keys", keys.size()},
            {"found_keys", result.size()},
            {"component", "RedisCacheService"}
        });
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Cache batch get operation failed", {
            {"keys_count", keys.size()},
            {"error", e.what()},
            {"component", "RedisCacheService"}
        });
    }
    
    return result;
}

long long RedisCacheService::incr(const std::string& key, long long delta) {
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        
        long long result;
        if (delta == 1) {
            result = redis_->incr(key);
        } else {
            result = redis_->incrby(key, delta);
        }
        
        LOG_DEBUG_JSON("Cache increment operation successful", {
            {"key", key},
            {"delta", delta},
            {"result", result},
            {"component", "RedisCacheService"}
        });
        
        return result;
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Cache increment operation failed", {
            {"key", key},
            {"delta", delta},
            {"error", e.what()},
            {"component", "RedisCacheService"}
        });
        return 0;
    }
}

long long RedisCacheService::ttl(const std::string& key) {
    try {
        std::lock_guard<std::mutex> lock(redisMutex_);
        return redis_->ttl(key);
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"key", key},
            {"error", e.what()},
            {"component", "RedisCacheService"}
        };
        LOG_ERROR_JSON("Cache TTL check failed", errorFields);
        return -2; // Key does not exist
    }
}

bool RedisCacheService::isConnected() {
    try {
        redis_->ping();
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool RedisCacheService::reconnect() {
    try {
        // 重新创建Redis连接
        sw::redis::ConnectionOptions connectionOpts;
        connectionOpts.host = host_;
        connectionOpts.port = port_;
        connectionOpts.password = password_;
        connectionOpts.db = database_;
        connectionOpts.connect_timeout = std::chrono::seconds(connectionTimeout_);
        
        sw::redis::ConnectionPoolOptions poolOpts;
        poolOpts.size = 8; // 默认连接池大小
        
        redis_ = std::make_unique<sw::redis::Redis>(connectionOpts, poolOpts);
        redis_->ping();
        
        LOG_INFO_JSON("Redis reconnection successful", {
            {"component", "RedisCacheService"}
        });
        
        return true;
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Redis reconnection failed", {
            {"error", e.what()},
            {"component", "RedisCacheService"}
        });
        return false;
    }
}

// =================================================================
// MemoryCacheService Implementation
// =================================================================

bool MemoryCacheService::set(const std::string& key, const std::string& value, int ttlSeconds) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    cache_[key] = CacheEntry(value, ttlSeconds);
    
    LOG_DEBUG_JSON("Memory cache set operation successful", {
        {"key", key},
        {"value_length", value.length()},
        {"ttl_seconds", ttlSeconds},
        {"component", "MemoryCacheService"}
    });
    
    return true;
}

std::optional<std::string> MemoryCacheService::get(const std::string& key) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        LOG_DEBUG_JSON("Memory cache miss", {
            {"key", key},
            {"component", "MemoryCacheService"}
        });
        return std::nullopt;
    }
    
    if (it->second.isExpired()) {
        cache_.erase(it);
        LOG_DEBUG_JSON("Memory cache expired entry removed", {
            {"key", key},
            {"component", "MemoryCacheService"}
        });
        return std::nullopt;
    }
    
    LOG_DEBUG_JSON("Memory cache hit", {
        {"key", key},
        {"value_length", it->second.value.length()},
        {"component", "MemoryCacheService"}
    });
    
    return it->second.value;
}

bool MemoryCacheService::del(const std::string& key) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    bool existed = cache_.erase(key) > 0;
    
    LOG_DEBUG_JSON("Memory cache delete operation", {
        {"key", key},
        {"existed", existed},
        {"component", "MemoryCacheService"}
    });
    
    return existed;
}

bool MemoryCacheService::exists(const std::string& key) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        return false;
    }
    
    if (it->second.isExpired()) {
        cache_.erase(it);
        return false;
    }
    
    return true;
}

bool MemoryCacheService::expire(const std::string& key, int ttlSeconds) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        return false;
    }
    
    if (ttlSeconds > 0) {
        it->second.expiryTime = std::chrono::steady_clock::now() + std::chrono::seconds(ttlSeconds);
        it->second.hasExpiry = true;
    } else {
        it->second.hasExpiry = false;
    }
    
    return true;
}

nlohmann::json MemoryCacheService::getStatus() {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    cleanupExpired();
    
    return nlohmann::json{
        {"service", "MemoryCacheService"},
        {"status", "operational"},
        {"total_keys", cache_.size()},
        {"type", "in_memory"}
    };
}

bool MemoryCacheService::flushAll() {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    cache_.clear();
    
    LOG_WARN_JSON("Memory cache flush all operation executed", {
        {"component", "MemoryCacheService"}
    });
    
    return true;
}

// Phase 7: MemoryCacheService不支持发布/订阅（仅Redis支持）
long MemoryCacheService::publish(const std::string& channel, const std::string& message) {
    LOG_WARN_JSON("Publish operation not supported by MemoryCacheService", {
        {"component", "MemoryCacheService"},
        {"channel", channel}
    });
    return -1; // 表示不支持
}

bool MemoryCacheService::subscribe(const std::vector<std::string>& channels, 
                                  std::function<void(const std::string&, const std::string&)> callback) {
    LOG_WARN_JSON("Subscribe operation not supported by MemoryCacheService", {
        {"component", "MemoryCacheService"}
    });
    return false; // 表示不支持
}

void MemoryCacheService::cleanupExpired() {
    auto now = std::chrono::steady_clock::now();
    auto it = cache_.begin();
    
    while (it != cache_.end()) {
        if (it->second.hasExpiry && now > it->second.expiryTime) {
            it = cache_.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace base
