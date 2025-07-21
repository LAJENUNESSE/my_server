#pragma once

#include <string>
#include <unordered_map>
#include <memory>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>
#include <stdexcept>
#include <nlohmann/json.hpp>

namespace Config {

// 配置值类型枚举
enum class ConfigType {
    STRING,
    INTEGER,
    DOUBLE,
    BOOLEAN,
    ARRAY
};

// 配置值基类
class ConfigValue {
public:
    virtual ~ConfigValue() = default;
    virtual ConfigType getType() const = 0;
    virtual std::string toString() const = 0;
    virtual std::unique_ptr<ConfigValue> clone() const = 0;
};

// 字符串配置值
class StringValue : public ConfigValue {
private:
    std::string value_;
    
public:
    explicit StringValue(const std::string& value) : value_(value) {}
    
    ConfigType getType() const override { return ConfigType::STRING; }
    std::string toString() const override { return value_; }
    const std::string& getValue() const { return value_; }
    void setValue(const std::string& value) { value_ = value; }
    
    std::unique_ptr<ConfigValue> clone() const override {
        return std::make_unique<StringValue>(value_);
    }
};

// 整数配置值
class IntegerValue : public ConfigValue {
private:
    int value_;
    
public:
    explicit IntegerValue(int value) : value_(value) {}
    
    ConfigType getType() const override { return ConfigType::INTEGER; }
    std::string toString() const override { return std::to_string(value_); }
    int getValue() const { return value_; }
    void setValue(int value) { value_ = value; }
    
    std::unique_ptr<ConfigValue> clone() const override {
        return std::make_unique<IntegerValue>(value_);
    }
};

// 浮点数配置值
class DoubleValue : public ConfigValue {
private:
    double value_;
    
public:
    explicit DoubleValue(double value) : value_(value) {}
    
    ConfigType getType() const override { return ConfigType::DOUBLE; }
    std::string toString() const override { return std::to_string(value_); }
    double getValue() const { return value_; }
    void setValue(double value) { value_ = value; }
    
    std::unique_ptr<ConfigValue> clone() const override {
        return std::make_unique<DoubleValue>(value_);
    }
};

// 布尔配置值
class BooleanValue : public ConfigValue {
private:
    bool value_;
    
public:
    explicit BooleanValue(bool value) : value_(value) {}
    
    ConfigType getType() const override { return ConfigType::BOOLEAN; }
    std::string toString() const override { return value_ ? "true" : "false"; }
    bool getValue() const { return value_; }
    void setValue(bool value) { value_ = value; }
    
    std::unique_ptr<ConfigValue> clone() const override {
        return std::make_unique<BooleanValue>(value_);
    }
};

// 数组配置值
class ArrayValue : public ConfigValue {
private:
    std::vector<std::string> values_;
    
public:
    explicit ArrayValue(const std::vector<std::string>& values) : values_(values) {}
    
    ConfigType getType() const override { return ConfigType::ARRAY; }
    std::string toString() const override {
        std::string result = "[";
        for (size_t i = 0; i < values_.size(); ++i) {
            if (i > 0) result += ", ";
            result += "\"" + values_[i] + "\"";
        }
        result += "]";
        return result;
    }
    
    const std::vector<std::string>& getValue() const { return values_; }
    void setValue(const std::vector<std::string>& values) { values_ = values; }
    void addValue(const std::string& value) { values_.push_back(value); }
    
    std::unique_ptr<ConfigValue> clone() const override {
        return std::make_unique<ArrayValue>(values_);
    }
};

// 配置管理器异常类
class ConfigException : public std::runtime_error {
public:
    explicit ConfigException(const std::string& message) 
        : std::runtime_error("Config Error: " + message) {}
};

// 主配置管理器类
class ConfigManager {
private:
    std::unordered_map<std::string, std::unique_ptr<ConfigValue>> config_;
    std::string configFile_;
    
    // 解析配置文件的辅助方法
    void parseConfigLine(const std::string& line);
    std::string trim(const std::string& str) const;
    std::unique_ptr<ConfigValue> parseValue(const std::string& value) const;
    std::vector<std::string> parseArray(const std::string& arrayStr) const;
    
    // JSON处理的辅助方法
    void parseJsonObject(const nlohmann::json& obj, const std::string& prefix);
    nlohmann::json buildJsonObject() const;
    std::string typeToString(ConfigType type) const;
    
public:
    ConfigManager() = default;
    explicit ConfigManager(const std::string& configFile);
    
    // 配置文件操作
    bool loadFromFile(const std::string& filename);
    bool saveToFile(const std::string& filename) const;
    void reload();
    
    // 配置值获取方法
    std::string getString(const std::string& key, const std::string& defaultValue = "") const;
    int getInt(const std::string& key, int defaultValue = 0) const;
    double getDouble(const std::string& key, double defaultValue = 0.0) const;
    bool getBool(const std::string& key, bool defaultValue = false) const;
    std::vector<std::string> getArray(const std::string& key, const std::vector<std::string>& defaultValue = {}) const;
    
    // 配置值设置方法
    void setString(const std::string& key, const std::string& value);
    void setInt(const std::string& key, int value);
    void setDouble(const std::string& key, double value);
    void setBool(const std::string& key, bool value);
    void setArray(const std::string& key, const std::vector<std::string>& values);
    
    // 通用方法
    bool hasKey(const std::string& key) const;
    void removeKey(const std::string& key);
    std::vector<std::string> getAllKeys() const;
    void clear();
    
    // 调试和打印方法
    void printAll() const;
    std::string toString() const;
};

// SSL配置专门管理器
class SslConfig {
private:
    ConfigManager& config_;
    
public:
    explicit SslConfig(ConfigManager& config) : config_(config) {}
    
    // SSL相关配置的便捷方法
    std::string getCertificatePath() const { return config_.getString("ssl.certificate", "server.crt"); }
    std::string getPrivateKeyPath() const { return config_.getString("ssl.private_key", "server.key"); }
    std::string getProtocolVersion() const { return config_.getString("ssl.protocol", "TLSv1.2"); }
    std::vector<std::string> getCipherSuites() const { 
        return config_.getArray("ssl.cipher_suites", {"ECDHE-RSA-AES128-GCM-SHA256", "ECDHE-RSA-AES256-GCM-SHA384"}); 
    }
    bool isEnabled() const { return config_.getBool("ssl.enabled", false); }
    int getPort() const { return config_.getInt("ssl.port", 8443); }
    
    // SSL配置设置方法
    void setCertificatePath(const std::string& path) { config_.setString("ssl.certificate", path); }
    void setPrivateKeyPath(const std::string& path) { config_.setString("ssl.private_key", path); }
    void setProtocolVersion(const std::string& version) { config_.setString("ssl.protocol", version); }
    void setCipherSuites(const std::vector<std::string>& suites) { config_.setArray("ssl.cipher_suites", suites); }
    void setEnabled(bool enabled) { config_.setBool("ssl.enabled", enabled); }
    void setPort(int port) { config_.setInt("ssl.port", port); }
};

// 服务器配置专门管理器
class ServerConfig {
private:
    ConfigManager& config_;
    
public:
    explicit ServerConfig(ConfigManager& config) : config_(config) {}
    
    // 服务器相关配置的便捷方法
    std::string getHost() const { return config_.getString("server.host", "0.0.0.0"); }
    int getPort() const { return config_.getInt("server.port", 8080); }
    int getThreadCount() const { return config_.getInt("server.thread_count", 4); }
    int getMaxConnections() const { return config_.getInt("server.max_connections", 1000); }
    std::string getStaticRoot() const { return config_.getString("server.static_root", "www"); }
    bool isKeepAliveEnabled() const { return config_.getBool("server.keep_alive", true); }
    int getKeepAliveTimeout() const { return config_.getInt("server.keep_alive_timeout", 60); }
    
    // 服务器配置设置方法
    void setHost(const std::string& host) { config_.setString("server.host", host); }
    void setPort(int port) { config_.setInt("server.port", port); }
    void setThreadCount(int count) { config_.setInt("server.thread_count", count); }
    void setMaxConnections(int max) { config_.setInt("server.max_connections", max); }
    void setStaticRoot(const std::string& root) { config_.setString("server.static_root", root); }
    void setKeepAliveEnabled(bool enabled) { config_.setBool("server.keep_alive", enabled); }
    void setKeepAliveTimeout(int timeout) { config_.setInt("server.keep_alive_timeout", timeout); }
};

} // namespace Config