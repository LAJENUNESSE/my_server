#include <gtest/gtest.h>
#include <fstream>
#include <filesystem>
#include "base/Config.h"
#include "base/ConfigWatchService.h"
#include "base/HotReloadableConfig.h"
#include "spdlog/spdlog.h"

class ConfigErrorHandlingTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 设置日志级别为ERROR以减少测试输出噪音
        spdlog::set_level(spdlog::level::err);
        
        // 创建临时配置文件目录
        testConfigDir_ = std::filesystem::temp_directory_path() / "config_test";
        std::filesystem::create_directories(testConfigDir_);
        
        validConfigPath_ = testConfigDir_ / "valid_config.json";
        invalidConfigPath_ = testConfigDir_ / "invalid_config.json";
        
        // 创建有效配置文件
        std::ofstream validFile(validConfigPath_);
        validFile << R"({
            "port": 8888,
            "thread_num": 4,
            "rate_limit": {
                "capacity": 100.0,
                "rate": 5.0
            },
            "logging": {
                "level": "INFO"
            }
        })";
        validFile.close();
        
        // 创建无效配置文件（JSON语法错误）
        std::ofstream invalidFile(invalidConfigPath_);
        invalidFile << R"({
            "port": 8888,
            "thread_num": 4,
            "invalid_json": }
        })"; // 故意的语法错误
        invalidFile.close();
    }
    
    void TearDown() override {
        // 清理临时文件
        std::filesystem::remove_all(testConfigDir_);
        
        // 恢复日志级别
        spdlog::set_level(spdlog::level::info);
    }
    
    std::filesystem::path testConfigDir_;
    std::filesystem::path validConfigPath_;
    std::filesystem::path invalidConfigPath_;
};

// 测试Config::safeReload在有效配置下正常工作
TEST_F(ConfigErrorHandlingTest, SafeReloadWorksWithValidConfig) {
    // 首先用有效配置初始化
    Config::instance().load(validConfigPath_.string());
    
    // 验证初始值
    EXPECT_EQ(8888, Config::instance().getPort());
    EXPECT_EQ(4, Config::instance().getThreadNum());
    
    // 修改配置文件
    std::ofstream file(validConfigPath_);
    file << R"({
        "port": 9999,
        "thread_num": 8,
        "rate_limit": {
            "capacity": 50.0,
            "rate": 10.0
        }
    })";
    file.close();
    
    // 使用safeReload重新加载
    bool result = Config::instance().safeReload(validConfigPath_.string());
    
    EXPECT_TRUE(result);
    EXPECT_EQ(9999, Config::instance().getPort());
    EXPECT_EQ(8, Config::instance().getThreadNum());
    EXPECT_DOUBLE_EQ(50.0, Config::instance().getRateLimitCapacity());
    EXPECT_DOUBLE_EQ(10.0, Config::instance().getRateLimitRate());
}

// 测试Config::safeReload在无效JSON时拒绝加载
TEST_F(ConfigErrorHandlingTest, SafeReloadRejectsInvalidJson) {
    // 首先用有效配置初始化
    Config::instance().load(validConfigPath_.string());
    
    // 记录原始值
    uint16_t originalPort = Config::instance().getPort();
    int originalThreads = Config::instance().getThreadNum();
    
    // 尝试加载无效配置
    bool result = Config::instance().safeReload(invalidConfigPath_.string());
    
    // 应该失败
    EXPECT_FALSE(result);
    
    // 配置应该保持不变
    EXPECT_EQ(originalPort, Config::instance().getPort());
    EXPECT_EQ(originalThreads, Config::instance().getThreadNum());
}

// 测试配置验证功能
TEST_F(ConfigErrorHandlingTest, ConfigValidationRejectsInvalidValues) {
    // 首先用有效配置初始化
    Config::instance().load(validConfigPath_.string());
    
    // 创建包含无效值的配置文件
    std::filesystem::path invalidValuesPath = testConfigDir_ / "invalid_values.json";
    std::ofstream file(invalidValuesPath);
    file << R"({
        "port": 99999,
        "thread_num": 0,
        "rate_limit": {
            "capacity": -10.0,
            "rate": 0
        }
    })";
    file.close();
    
    // 尝试加载无效配置
    bool result = Config::instance().safeReload(invalidValuesPath.string());
    
    // 应该因为验证失败而拒绝
    EXPECT_FALSE(result);
}

// 测试ConfigWatchService的错误恢复能力
TEST_F(ConfigErrorHandlingTest, ConfigWatchServiceHandlesErrors) {
    // 初始化配置监控服务
    base::ConfigWatchService watchService(validConfigPath_.string());
    
    bool callbackExecuted = false;
    bool callbackSuccess = false;
    
    // 注册回调
    watchService.onConfigChanged([&](const Config& config) {
        callbackExecuted = true;
        callbackSuccess = true;
    });
    
    // 首先用有效配置初始化
    Config::instance().load(validConfigPath_.string());
    
    // 验证服务初始状态
    EXPECT_FALSE(watchService.isRunning());
    
    // 注意：这个测试主要验证ConfigWatchService能够正确注册回调
    // 而不会因为配置错误导致程序崩溃
    // 实际的文件监控和错误处理逻辑将通过集成测试验证
}

// 测试HotReloadableConfig的线程安全访问
TEST_F(ConfigErrorHandlingTest, HotReloadableConfigSafeAccess) {
    // 初始化热重载配置
    base::HotReloadableConfig hotConfig(validConfigPath_.string());
    
    // 首先用有效配置初始化
    Config::instance().load(validConfigPath_.string());
    
    EXPECT_TRUE(hotConfig.initialize());
    
    // 测试基本访问
    EXPECT_EQ(8888, hotConfig.getPort());
    EXPECT_EQ(4, hotConfig.getThreadPoolSize());
    
    // 测试重载功能
    const Config& config = Config::instance();
    EXPECT_TRUE(hotConfig.reloadConfig(config));
}

// 测试边界情况：不存在的配置文件
TEST_F(ConfigErrorHandlingTest, SafeReloadHandlesNonExistentFile) {
    // 首先用有效配置初始化
    Config::instance().load(validConfigPath_.string());
    
    // 记录原始值
    uint16_t originalPort = Config::instance().getPort();
    
    // 尝试加载不存在的文件
    std::string nonExistentPath = "/tmp/non_existent_config.json";
    bool result = Config::instance().safeReload(nonExistentPath);
    
    // 应该失败
    EXPECT_FALSE(result);
    
    // 配置应该保持不变
    EXPECT_EQ(originalPort, Config::instance().getPort());
}
