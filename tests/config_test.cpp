#include "gtest/gtest.h"
#include "base/Config.h"
#include <fstream>
#include <filesystem>

using namespace Config;

class ConfigManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        // 创建测试配置文件
        testConfigFile_ = "test_config.json";
        createTestConfigFile();
    }
    
    void TearDown() override {
        // 清理测试文件
        if (std::filesystem::exists(testConfigFile_)) {
            std::filesystem::remove(testConfigFile_);
        }
    }
    
    void createTestConfigFile() {
        std::ofstream file(testConfigFile_);
        file << R"({
  "server": {
    "host": "127.0.0.1",
    "port": 9090,
    "thread_count": 8,
    "keep_alive": true
  },
  "ssl": {
    "enabled": false,
    "certificate": "test.crt",
    "port": 9443
  },
  "test_array": ["item1", "item2", "item3"],
  "test_double": 3.14,
  "test_string": "hello world"
})";
        file.close();
    }

private:
    std::string testConfigFile_;

protected:
    std::string getTestConfigFile() const { return testConfigFile_; }
};

// 测试配置文件加载
TEST_F(ConfigManagerTest, LoadFromFile) {
    ConfigManager config;
    EXPECT_TRUE(config.loadFromFile(getTestConfigFile()));
    
    // 测试基本值获取
    EXPECT_EQ(config.getString("server.host"), "127.0.0.1");
    EXPECT_EQ(config.getInt("server.port"), 9090);
    EXPECT_EQ(config.getInt("server.thread_count"), 8);
    EXPECT_EQ(config.getBool("server.keep_alive"), true);
    EXPECT_EQ(config.getBool("ssl.enabled"), false);
    EXPECT_EQ(config.getDouble("test_double"), 3.14);
    EXPECT_EQ(config.getString("test_string"), "hello world");
    
    // 测试数组
    std::vector<std::string> expectedArray = {"item1", "item2", "item3"};
    EXPECT_EQ(config.getArray("test_array"), expectedArray);
}

// 测试默认值
TEST_F(ConfigManagerTest, DefaultValues) {
    ConfigManager config;
    
    // 不存在的键应该返回默认值
    EXPECT_EQ(config.getString("nonexistent", "default"), "default");
    EXPECT_EQ(config.getInt("nonexistent", 42), 42);
    EXPECT_EQ(config.getDouble("nonexistent", 1.23), 1.23);
    EXPECT_EQ(config.getBool("nonexistent", true), true);
    
    std::vector<std::string> defaultArray = {"default1", "default2"};
    EXPECT_EQ(config.getArray("nonexistent", defaultArray), defaultArray);
}

// 测试配置值设置
TEST_F(ConfigManagerTest, SetValues) {
    ConfigManager config;
    
    config.setString("test.string", "new value");
    config.setInt("test.integer", 123);
    config.setDouble("test.double", 4.56);
    config.setBool("test.boolean", true);
    
    std::vector<std::string> testArray = {"a", "b", "c"};
    config.setArray("test.array", testArray);
    
    // 验证设置的值
    EXPECT_EQ(config.getString("test.string"), "new value");
    EXPECT_EQ(config.getInt("test.integer"), 123);
    EXPECT_EQ(config.getDouble("test.double"), 4.56);
    EXPECT_EQ(config.getBool("test.boolean"), true);
    EXPECT_EQ(config.getArray("test.array"), testArray);
}

// 测试键操作
TEST_F(ConfigManagerTest, KeyOperations) {
    ConfigManager config;
    config.loadFromFile(getTestConfigFile());
    
    // 测试键存在检查
    EXPECT_TRUE(config.hasKey("server.host"));
    EXPECT_TRUE(config.hasKey("server.port"));
    EXPECT_FALSE(config.hasKey("nonexistent.key"));
    
    // 测试获取所有键
    auto keys = config.getAllKeys();
    EXPECT_GT(keys.size(), 0);
    
    // 验证某些预期的键存在
    bool foundServerHost = false;
    bool foundServerPort = false;
    for (const auto& key : keys) {
        if (key == "server.host") foundServerHost = true;
        if (key == "server.port") foundServerPort = true;
    }
    EXPECT_TRUE(foundServerHost);
    EXPECT_TRUE(foundServerPort);
    
    // 测试删除键
    config.removeKey("server.host");
    EXPECT_FALSE(config.hasKey("server.host"));
}

// 测试配置保存
TEST_F(ConfigManagerTest, SaveToFile) {
    ConfigManager config;
    
    // 设置一些配置值
    config.setString("app.name", "test_app");
    config.setInt("app.version", 2);
    config.setBool("app.debug", true);
    
    std::vector<std::string> features = {"feature1", "feature2"};
    config.setArray("app.features", features);
    
    // 保存到文件
    std::string saveFile = "test_save.json";
    EXPECT_TRUE(config.saveToFile(saveFile));
    
    // 重新加载并验证
    ConfigManager newConfig;
    EXPECT_TRUE(newConfig.loadFromFile(saveFile));
    
    EXPECT_EQ(newConfig.getString("app.name"), "test_app");
    EXPECT_EQ(newConfig.getInt("app.version"), 2);
    EXPECT_EQ(newConfig.getBool("app.debug"), true);
    EXPECT_EQ(newConfig.getArray("app.features"), features);
    
    // 清理
    if (std::filesystem::exists(saveFile)) {
        std::filesystem::remove(saveFile);
    }
}

// 测试SSL配置管理器
TEST_F(ConfigManagerTest, SslConfig) {
    ConfigManager config;
    config.loadFromFile(getTestConfigFile());
    
    SslConfig sslConfig(config);
    
    // 测试默认值和读取
    EXPECT_EQ(sslConfig.getCertificatePath(), "test.crt");
    EXPECT_EQ(sslConfig.getPrivateKeyPath(), "server.key"); // 默认值
    EXPECT_EQ(sslConfig.isEnabled(), false);
    EXPECT_EQ(sslConfig.getPort(), 9443);
    
    // 测试设置
    sslConfig.setCertificatePath("new.crt");
    sslConfig.setEnabled(true);
    sslConfig.setPort(8443);
    
    EXPECT_EQ(sslConfig.getCertificatePath(), "new.crt");
    EXPECT_EQ(sslConfig.isEnabled(), true);
    EXPECT_EQ(sslConfig.getPort(), 8443);
}

// 测试服务器配置管理器
TEST_F(ConfigManagerTest, ServerConfig) {
    ConfigManager config;
    config.loadFromFile(getTestConfigFile());
    
    ServerConfig serverConfig(config);
    
    // 测试读取
    EXPECT_EQ(serverConfig.getHost(), "127.0.0.1");
    EXPECT_EQ(serverConfig.getPort(), 9090);
    EXPECT_EQ(serverConfig.getThreadCount(), 8);
    EXPECT_EQ(serverConfig.isKeepAliveEnabled(), true);
    
    // 测试默认值
    EXPECT_EQ(serverConfig.getMaxConnections(), 1000); // 默认值
    EXPECT_EQ(serverConfig.getStaticRoot(), "www"); // 默认值
    
    // 测试设置
    serverConfig.setHost("0.0.0.0");
    serverConfig.setPort(8080);
    serverConfig.setMaxConnections(2000);
    
    EXPECT_EQ(serverConfig.getHost(), "0.0.0.0");
    EXPECT_EQ(serverConfig.getPort(), 8080);
    EXPECT_EQ(serverConfig.getMaxConnections(), 2000);
}

// 测试配置重载
TEST_F(ConfigManagerTest, ReloadConfig) {
    ConfigManager config(getTestConfigFile());
    
    // 初始值
    EXPECT_EQ(config.getInt("server.port"), 9090);
    
    // 修改配置文件
    std::ofstream file(getTestConfigFile());
    file << R"({
  "server": {
    "host": "192.168.1.1",
    "port": 7070
  }
})";
    file.close();
    
    // 重载配置
    config.reload();
    
    // 验证新值
    EXPECT_EQ(config.getString("server.host"), "192.168.1.1");
    EXPECT_EQ(config.getInt("server.port"), 7070);
}

// 测试错误处理
TEST_F(ConfigManagerTest, ErrorHandling) {
    ConfigManager config;
    
    // 加载不存在的文件应该失败
    EXPECT_FALSE(config.loadFromFile("nonexistent_file.json"));
    
    // 保存到无效路径应该失败
    EXPECT_FALSE(config.saveToFile("/invalid/path/file.json"));
}

// 测试清空配置
TEST_F(ConfigManagerTest, ClearConfig) {
    ConfigManager config;
    config.loadFromFile(getTestConfigFile());
    
    // 确保有配置
    EXPECT_TRUE(config.hasKey("server.host"));
    EXPECT_GT(config.getAllKeys().size(), 0);
    
    // 清空配置
    config.clear();
    
    // 验证配置已清空
    EXPECT_FALSE(config.hasKey("server.host"));
    EXPECT_EQ(config.getAllKeys().size(), 0);
}
