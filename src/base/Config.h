#pragma once

#include <string>
#include <fstream>
#include "nlohmann/json.hpp"
#include "spdlog/spdlog.h"

// Config 类，使用单例模式
class Config
{
public:
    // 获取单例实例
    static Config &instance()
    {
        static Config config;
        return config;
    }

    // 加载配置文件 (初始化时使用，失败会退出程序)
    void load(const std::string &filename)
    {
        std::ifstream f(filename);
        if (!f.is_open())
        {
            spdlog::critical("Could not open config file: {}", filename);
            exit(EXIT_FAILURE);
        }

        try
        {
            data_ = nlohmann::json::parse(f);
            spdlog::info("Config file loaded successfully: {}", filename);
        }
        catch (nlohmann::json::parse_error &e)
        {
            spdlog::critical("Failed to parse config file: {}. Error: {}", filename, e.what());
            exit(EXIT_FAILURE);
        }
    }

    // 安全重载配置文件 (热重载时使用，失败不会退出程序)
    bool safeReload(const std::string &filename)
    {
        std::ifstream f(filename);
        if (!f.is_open())
        {
            spdlog::error("Could not open config file for reload: {}", filename);
            return false;
        }

        try
        {
            // 先解析到临时变量，验证JSON语法正确性
            nlohmann::json tempData = nlohmann::json::parse(f);
            
            // 验证配置有效性
            if (!validateConfiguration(tempData))
            {
                spdlog::error("Configuration validation failed for file: {}", filename);
                return false;
            }
            
            // 备份当前配置
            nlohmann::json backup = data_;
            
            // 应用新配置
            data_ = std::move(tempData);
            
            spdlog::info("Config file reloaded successfully: {}", filename);
            return true;
        }
        catch (const nlohmann::json::parse_error &e)
        {
            spdlog::error("Failed to parse config file during reload: {}. Error: {}", filename, e.what());
            return false;
        }
        catch (const std::exception &e)
        {
            spdlog::error("Exception during config reload: {}. Error: {}", filename, e.what());
            return false;
        }
    }

    // 获取配置项的函数
    uint16_t getPort() const
    {
        return data_.value("port", 8888); // 提供一个默认值
    }

    int getThreadNum() const
    {
        return data_.value("thread_num", 4);
    }

    double getRateLimitCapacity() const
    {
        return data_.value("rate_limit", nlohmann::json::object()).value("capacity", 100.0);
    }

    double getRateLimitRate() const
    {
        return data_.value("rate_limit", nlohmann::json::object()).value("rate", 5.0);
    }

    // 获取静态资源根目录（默认 "www"）
    std::string getWebRoot() const
    {
        return data_.value("web_root", std::string("www"));
    }

    /**
     * @brief 获取数据库配置
     * @return 数据库配置的JSON对象
     */
    nlohmann::json getDatabaseConfig() const
    {
        return data_.value("database", nlohmann::json::object());
    }

    /**
     * @brief 获取Redis配置
     * @return Redis配置的JSON对象
     */
    nlohmann::json getRedisConfig() const
    {
        return data_.value("redis", nlohmann::json::object());
    }

    // 获取原始JSON数据 (仅用于调试和测试)
    const nlohmann::json& getRawData() const
    {
        return data_;
    }

private:
    // 私有化构造函数、析构函数和拷贝操作，以实现单例
    Config() = default;
    ~Config() = default;
    Config(const Config &) = delete;
    Config &operator=(const Config &) = delete;

    // 配置验证方法
    bool validateConfiguration(const nlohmann::json& config) const
    {
        try
        {
            // 验证必需的配置项
            if (config.contains("port"))
            {
                auto port = config["port"];
                if (!port.is_number_integer() || port < 1 || port > 65535)
                {
                    spdlog::error("Invalid port value: {}. Must be between 1-65535", port.dump());
                    return false;
                }
            }

            if (config.contains("thread_num"))
            {
                auto threads = config["thread_num"];
                if (!threads.is_number_integer() || threads < 1 || threads > 128)
                {
                    spdlog::error("Invalid thread_num value: {}. Must be between 1-128", threads.dump());
                    return false;
                }
            }

            // 验证速率限制配置
            if (config.contains("rate_limit"))
            {
                auto rateLimit = config["rate_limit"];
                if (!rateLimit.is_object())
                {
                    spdlog::error("rate_limit must be an object");
                    return false;
                }

                if (rateLimit.contains("capacity"))
                {
                    auto capacity = rateLimit["capacity"];
                    if (!capacity.is_number() || capacity <= 0)
                    {
                        spdlog::error("Invalid rate_limit.capacity value: {}. Must be positive number", capacity.dump());
                        return false;
                    }
                }

                if (rateLimit.contains("rate"))
                {
                    auto rate = rateLimit["rate"];
                    if (!rate.is_number() || rate <= 0)
                    {
                        spdlog::error("Invalid rate_limit.rate value: {}. Must be positive number", rate.dump());
                        return false;
                    }
                }
            }

            // 验证静态目录配置
            if (config.contains("web_root"))
            {
                auto webRoot = config["web_root"];
                if (!webRoot.is_string())
                {
                    spdlog::error("web_root must be a string path");
                    return false;
                }
            }

            // 验证日志配置
            if (config.contains("logging"))
            {
                auto logging = config["logging"];
                if (!logging.is_object())
                {
                    spdlog::error("logging must be an object");
                    return false;
                }

                if (logging.contains("level"))
                {
                    auto level = logging["level"];
                    if (!level.is_string())
                    {
                        spdlog::error("logging.level must be a string");
                        return false;
                    }
                    std::string levelStr = level;
                    if (levelStr != "TRACE" && levelStr != "DEBUG" && levelStr != "INFO" && 
                        levelStr != "WARN" && levelStr != "ERROR" && levelStr != "CRITICAL")
                    {
                        spdlog::error("Invalid logging.level value: {}. Must be one of TRACE/DEBUG/INFO/WARN/ERROR/CRITICAL", levelStr);
                        return false;
                    }
                }
            }

            spdlog::debug("Configuration validation passed");
            return true;
        }
        catch (const std::exception& e)
        {
            spdlog::error("Exception during configuration validation: {}", e.what());
            return false;
        }
    }

    nlohmann::json data_;
};
