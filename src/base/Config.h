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

    // 加载配置文件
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

private:
    // 私有化构造函数、析构函数和拷贝操作，以实现单例
    Config() = default;
    ~Config() = default;
    Config(const Config &) = delete;
    Config &operator=(const Config &) = delete;

    nlohmann::json data_;
};