#include "Config.h"
#include <nlohmann/json.hpp>

namespace Config {

// ConfigManager 构造函数
ConfigManager::ConfigManager(const std::string& configFile) : configFile_(configFile) {
    if (!configFile.empty()) {
        loadFromFile(configFile);
    }
}

// 解析配置行的辅助方法（用于简单的键=值格式）
void ConfigManager::parseConfigLine(const std::string& line) {
    size_t equalPos = line.find('=');
    if (equalPos == std::string::npos) return;
    
    std::string key = trim(line.substr(0, equalPos));
    std::string value = trim(line.substr(equalPos + 1));
    
    if (key.empty()) return;
    
    config_[key] = parseValue(value);
}

// 字符串修剪函数
std::string ConfigManager::trim(const std::string& str) const {
    size_t start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

// 解析配置值
std::unique_ptr<ConfigValue> ConfigManager::parseValue(const std::string& value) const {
    std::string trimmedValue = trim(value);
    
    // 移除引号
    if (trimmedValue.size() >= 2 && 
        ((trimmedValue.front() == '"' && trimmedValue.back() == '"') ||
         (trimmedValue.front() == '\'' && trimmedValue.back() == '\''))) {
        trimmedValue = trimmedValue.substr(1, trimmedValue.size() - 2);
    }
    
    // 检查是否是数组格式
    if (trimmedValue.front() == '[' && trimmedValue.back() == ']') {
        return std::make_unique<ArrayValue>(parseArray(trimmedValue));
    }
    
    // 检查是否是布尔值
    if (trimmedValue == "true" || trimmedValue == "false") {
        return std::make_unique<BooleanValue>(trimmedValue == "true");
    }
    
    // 检查是否是整数
    bool isInteger = true;
    bool hasDecimal = false;
    for (char c : trimmedValue) {
        if (!std::isdigit(c) && c != '-' && c != '+') {
            if (c == '.' && !hasDecimal) {
                hasDecimal = true;
                isInteger = false;
            } else {
                isInteger = false;
                hasDecimal = false;
                break;
            }
        }
    }
    
    if (isInteger && !trimmedValue.empty()) {
        return std::make_unique<IntegerValue>(std::stoi(trimmedValue));
    }
    
    if (hasDecimal && !trimmedValue.empty()) {
        return std::make_unique<DoubleValue>(std::stod(trimmedValue));
    }
    
    // 默认作为字符串处理
    return std::make_unique<StringValue>(trimmedValue);
}

// 解析数组值
std::vector<std::string> ConfigManager::parseArray(const std::string& arrayStr) const {
    std::vector<std::string> result;
    std::string content = arrayStr.substr(1, arrayStr.size() - 2); // 移除 [ ]
    
    std::stringstream ss(content);
    std::string item;
    
    while (std::getline(ss, item, ',')) {
        std::string trimmedItem = trim(item);
        if (!trimmedItem.empty()) {
            // 移除引号
            if (trimmedItem.size() >= 2 && 
                ((trimmedItem.front() == '"' && trimmedItem.back() == '"') ||
                 (trimmedItem.front() == '\'' && trimmedItem.back() == '\''))) {
                trimmedItem = trimmedItem.substr(1, trimmedItem.size() - 2);
            }
            result.push_back(trimmedItem);
        }
    }
    
    return result;
}

// 从JSON文件加载配置
bool ConfigManager::loadFromFile(const std::string& filename) {
    try {
        std::ifstream file(filename);
        if (!file.is_open()) {
            std::cerr << "Warning: Could not open config file: " << filename << std::endl;
            return false;
        }
        
        nlohmann::json j;
        file >> j;
        
        // 递归解析JSON对象
        parseJsonObject(j, "");
        
        configFile_ = filename;
        return true;
    } catch (const std::exception& e) {
        std::cerr << "Error loading config file " << filename << ": " << e.what() << std::endl;
        return false;
    }
}

// 递归解析JSON对象的辅助方法
void ConfigManager::parseJsonObject(const nlohmann::json& obj, const std::string& prefix) {
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        std::string key = prefix.empty() ? it.key() : prefix + "." + it.key();
        
        if (it.value().is_object()) {
            parseJsonObject(it.value(), key);
        } else if (it.value().is_array()) {
            std::vector<std::string> arrayValues;
            for (const auto& item : it.value()) {
                if (item.is_string()) {
                    arrayValues.push_back(item.get<std::string>());
                } else {
                    arrayValues.push_back(item.dump());
                }
            }
            config_[key] = std::make_unique<ArrayValue>(arrayValues);
        } else if (it.value().is_string()) {
            config_[key] = std::make_unique<StringValue>(it.value().get<std::string>());
        } else if (it.value().is_number_integer()) {
            config_[key] = std::make_unique<IntegerValue>(it.value().get<int>());
        } else if (it.value().is_number_float()) {
            config_[key] = std::make_unique<DoubleValue>(it.value().get<double>());
        } else if (it.value().is_boolean()) {
            config_[key] = std::make_unique<BooleanValue>(it.value().get<bool>());
        }
    }
}

// 保存配置到JSON文件
bool ConfigManager::saveToFile(const std::string& filename) const {
    try {
        nlohmann::json j = buildJsonObject();
        
        std::ofstream file(filename);
        if (!file.is_open()) {
            std::cerr << "Error: Could not open file for writing: " << filename << std::endl;
            return false;
        }
        
        file << j.dump(4); // 4空格缩进的美化输出
        return true;
    } catch (const std::exception& e) {
        std::cerr << "Error saving config file " << filename << ": " << e.what() << std::endl;
        return false;
    }
}

// 构建JSON对象的辅助方法
nlohmann::json ConfigManager::buildJsonObject() const {
    nlohmann::json j;
    
    for (const auto& [key, value] : config_) {
        nlohmann::json* current = &j;
        std::stringstream ss(key);
        std::string part;
        std::vector<std::string> parts;
        
        // 分割键路径
        while (std::getline(ss, part, '.')) {
            parts.push_back(part);
        }
        
        // 创建嵌套对象
        for (size_t i = 0; i < parts.size() - 1; ++i) {
            if (!current->contains(parts[i])) {
                (*current)[parts[i]] = nlohmann::json::object();
            }
            current = &(*current)[parts[i]];
        }
        
        // 设置最终值
        const std::string& finalKey = parts.back();
        switch (value->getType()) {
            case ConfigType::STRING:
                (*current)[finalKey] = static_cast<const StringValue*>(value.get())->getValue();
                break;
            case ConfigType::INTEGER:
                (*current)[finalKey] = static_cast<const IntegerValue*>(value.get())->getValue();
                break;
            case ConfigType::DOUBLE:
                (*current)[finalKey] = static_cast<const DoubleValue*>(value.get())->getValue();
                break;
            case ConfigType::BOOLEAN:
                (*current)[finalKey] = static_cast<const BooleanValue*>(value.get())->getValue();
                break;
            case ConfigType::ARRAY:
                (*current)[finalKey] = static_cast<const ArrayValue*>(value.get())->getValue();
                break;
        }
    }
    
    return j;
}

// 重新加载配置文件
void ConfigManager::reload() {
    if (!configFile_.empty()) {
        clear();
        loadFromFile(configFile_);
    }
}

// 配置值获取方法实现
std::string ConfigManager::getString(const std::string& key, const std::string& defaultValue) const {
    auto it = config_.find(key);
    if (it != config_.end() && it->second->getType() == ConfigType::STRING) {
        return static_cast<const StringValue*>(it->second.get())->getValue();
    }
    return defaultValue;
}

int ConfigManager::getInt(const std::string& key, int defaultValue) const {
    auto it = config_.find(key);
    if (it != config_.end() && it->second->getType() == ConfigType::INTEGER) {
        return static_cast<const IntegerValue*>(it->second.get())->getValue();
    }
    return defaultValue;
}

double ConfigManager::getDouble(const std::string& key, double defaultValue) const {
    auto it = config_.find(key);
    if (it != config_.end() && it->second->getType() == ConfigType::DOUBLE) {
        return static_cast<const DoubleValue*>(it->second.get())->getValue();
    }
    return defaultValue;
}

bool ConfigManager::getBool(const std::string& key, bool defaultValue) const {
    auto it = config_.find(key);
    if (it != config_.end() && it->second->getType() == ConfigType::BOOLEAN) {
        return static_cast<const BooleanValue*>(it->second.get())->getValue();
    }
    return defaultValue;
}

std::vector<std::string> ConfigManager::getArray(const std::string& key, const std::vector<std::string>& defaultValue) const {
    auto it = config_.find(key);
    if (it != config_.end() && it->second->getType() == ConfigType::ARRAY) {
        return static_cast<const ArrayValue*>(it->second.get())->getValue();
    }
    return defaultValue;
}

// 配置值设置方法实现
void ConfigManager::setString(const std::string& key, const std::string& value) {
    config_[key] = std::make_unique<StringValue>(value);
}

void ConfigManager::setInt(const std::string& key, int value) {
    config_[key] = std::make_unique<IntegerValue>(value);
}

void ConfigManager::setDouble(const std::string& key, double value) {
    config_[key] = std::make_unique<DoubleValue>(value);
}

void ConfigManager::setBool(const std::string& key, bool value) {
    config_[key] = std::make_unique<BooleanValue>(value);
}

void ConfigManager::setArray(const std::string& key, const std::vector<std::string>& values) {
    config_[key] = std::make_unique<ArrayValue>(values);
}

// 通用方法实现
bool ConfigManager::hasKey(const std::string& key) const {
    return config_.find(key) != config_.end();
}

void ConfigManager::removeKey(const std::string& key) {
    config_.erase(key);
}

std::vector<std::string> ConfigManager::getAllKeys() const {
    std::vector<std::string> keys;
    for (const auto& [key, value] : config_) {
        keys.push_back(key);
    }
    return keys;
}

void ConfigManager::clear() {
    config_.clear();
}

// 调试和打印方法实现
void ConfigManager::printAll() const {
    std::cout << toString() << std::endl;
}

std::string ConfigManager::toString() const {
    std::stringstream ss;
    ss << "Configuration:\n";
    for (const auto& [key, value] : config_) {
        ss << "  " << key << " = " << value->toString() << " (" << typeToString(value->getType()) << ")\n";
    }
    return ss.str();
}

// 辅助方法：将配置类型转换为字符串
std::string ConfigManager::typeToString(ConfigType type) const {
    switch (type) {
        case ConfigType::STRING: return "string";
        case ConfigType::INTEGER: return "integer";
        case ConfigType::DOUBLE: return "double";
        case ConfigType::BOOLEAN: return "boolean";
        case ConfigType::ARRAY: return "array";
        default: return "unknown";
    }
}

} // namespace Config
