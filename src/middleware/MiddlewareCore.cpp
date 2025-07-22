#include "Middleware.h"
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <iostream>

namespace middleware {

// MiddlewareContext实现
void MiddlewareContext::setData(const std::string& key, const std::string& value) {
    data_[key] = value;
}

std::string MiddlewareContext::getData(const std::string& key, const std::string& defaultValue) const {
    auto it = data_.find(key);
    return (it != data_.end()) ? it->second : defaultValue;
}

bool MiddlewareContext::hasData(const std::string& key) const {
    return data_.find(key) != data_.end();
}

void MiddlewareContext::removeData(const std::string& key) {
    data_.erase(key);
}

void MiddlewareContext::clearData() {
    data_.clear();
}

std::vector<std::string> MiddlewareContext::getAllKeys() const {
    std::vector<std::string> keys;
    for (const auto& pair : data_) {
        keys.push_back(pair.first);
    }
    return keys;
}

// 基础中间件实现
BaseMiddleware::BaseMiddleware(const std::string& name, int priority) 
    : name_(name), priority_(priority) {}

std::string BaseMiddleware::getName() const {
    return name_;
}

int BaseMiddleware::getPriority() const {
    return priority_;
}

void BaseMiddleware::setPriority(int priority) {
    priority_ = priority;
}

// 辅助函数
std::string joinStrings(const std::vector<std::string>& strings, const std::string& separator) {
    if (strings.empty()) return "";
    
    std::ostringstream result;
    for (size_t i = 0; i < strings.size(); ++i) {
        if (i > 0) result << separator;
        result << strings[i];
    }
    return result.str();
}

std::string truncateString(const std::string& str, size_t maxLength) {
    if (str.length() <= maxLength) {
        return str;
    }
    return str.substr(0, maxLength) + "...";
}

std::string getCurrentTimestamp() {
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    
    std::stringstream ss;
    ss << std::put_time(std::localtime(&time_t), "%Y-%m-%d %H:%M:%S");
    return ss.str();
}

bool matchesPattern(const std::string& path, const std::string& pattern) {
    if (pattern == "*") return true;
    if (pattern.empty()) return path.empty();
    
    // 简单的通配符匹配
    if (pattern.back() == '*') {
        std::string prefix = pattern.substr(0, pattern.length() - 1);
        return path.substr(0, prefix.length()) == prefix;
    }
    
    return path == pattern;
}

} // namespace middleware
