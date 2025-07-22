#include "base/Config.h"
#include <iostream>

using namespace Config;

void demonstrateConfigManager() {
    std::cout << "=== 配置管理系统演示 ===" << std::endl;
    
    // 1. 创建配置管理器并加载配置
    std::cout << "\n1. 加载JSON配置文件:" << std::endl;
    ConfigManager config;
    if (config.loadFromFile("config.json")) {
        std::cout << "   ✓ 配置文件加载成功" << std::endl;
    } else {
        std::cout << "   ✗ 配置文件加载失败，使用默认配置演示" << std::endl;
        
        // 设置一些演示配置
        config.setString("server.host", "127.0.0.1");
        config.setInt("server.port", 8080);
        config.setInt("server.thread_count", 4);
        config.setBool("server.keep_alive", true);
        config.setString("ssl.certificate", "server.crt");
        config.setBool("ssl.enabled", true);
        config.setInt("ssl.port", 8443);
        
        std::vector<std::string> ciphers = {"ECDHE-RSA-AES128-GCM-SHA256", "ECDHE-RSA-AES256-GCM-SHA384"};
        config.setArray("ssl.cipher_suites", ciphers);
    }
    
    // 2. 展示基本配置读取
    std::cout << "\n2. 基本配置读取:" << std::endl;
    std::cout << "   服务器主机: " << config.getString("server.host", "默认主机") << std::endl;
    std::cout << "   服务器端口: " << config.getInt("server.port", 80) << std::endl;
    std::cout << "   线程数量: " << config.getInt("server.thread_count", 1) << std::endl;
    std::cout << "   保持连接: " << (config.getBool("server.keep_alive", false) ? "是" : "否") << std::endl;
    
    // 3. 展示数组配置
    std::cout << "\n3. 数组配置读取:" << std::endl;
    auto cipherSuites = config.getArray("ssl.cipher_suites", {});
    std::cout << "   SSL密码套件:" << std::endl;
    for (size_t i = 0; i < cipherSuites.size(); ++i) {
        std::cout << "     " << (i + 1) << ". " << cipherSuites[i] << std::endl;
    }
    
    // 4. 展示专门的配置管理器
    std::cout << "\n4. 专门配置管理器演示:" << std::endl;
    
    // SSL配置管理器
    SslConfig sslConfig(config);
    std::cout << "   SSL配置:" << std::endl;
    std::cout << "     启用状态: " << (sslConfig.isEnabled() ? "启用" : "禁用") << std::endl;
    std::cout << "     证书路径: " << sslConfig.getCertificatePath() << std::endl;
    std::cout << "     私钥路径: " << sslConfig.getPrivateKeyPath() << std::endl;
    std::cout << "     SSL端口: " << sslConfig.getPort() << std::endl;
    std::cout << "     协议版本: " << sslConfig.getProtocolVersion() << std::endl;
    
    // 服务器配置管理器
    ServerConfig serverConfig(config);
    std::cout << "\n   服务器配置:" << std::endl;
    std::cout << "     监听主机: " << serverConfig.getHost() << std::endl;
    std::cout << "     监听端口: " << serverConfig.getPort() << std::endl;
    std::cout << "     线程数量: " << serverConfig.getThreadCount() << std::endl;
    std::cout << "     最大连接: " << serverConfig.getMaxConnections() << std::endl;
    std::cout << "     静态文件根目录: " << serverConfig.getStaticRoot() << std::endl;
    std::cout << "     Keep-Alive: " << (serverConfig.isKeepAliveEnabled() ? "启用" : "禁用") << std::endl;
    std::cout << "     Keep-Alive超时: " << serverConfig.getKeepAliveTimeout() << "秒" << std::endl;
    
    // 5. 展示配置修改和保存
    std::cout << "\n5. 配置修改和保存演示:" << std::endl;
    
    // 修改一些配置
    serverConfig.setHost("0.0.0.0");
    serverConfig.setPort(9090);
    serverConfig.setThreadCount(8);
    sslConfig.setEnabled(false);
    
    std::cout << "   ✓ 配置已修改" << std::endl;
    std::cout << "     新的主机: " << serverConfig.getHost() << std::endl;
    std::cout << "     新的端口: " << serverConfig.getPort() << std::endl;
    std::cout << "     新的线程数: " << serverConfig.getThreadCount() << std::endl;
    std::cout << "     SSL状态: " << (sslConfig.isEnabled() ? "启用" : "禁用") << std::endl;
    
    // 保存配置到新文件
    std::string outputFile = "demo_config_output.json";
    if (config.saveToFile(outputFile)) {
        std::cout << "   ✓ 配置已保存到 " << outputFile << std::endl;
    } else {
        std::cout << "   ✗ 配置保存失败" << std::endl;
    }
    
    // 6. 展示键操作
    std::cout << "\n6. 键操作演示:" << std::endl;
    auto allKeys = config.getAllKeys();
    std::cout << "   总配置项数量: " << allKeys.size() << std::endl;
    std::cout << "   前5个配置键:" << std::endl;
    for (size_t i = 0; i < std::min(allKeys.size(), size_t(5)); ++i) {
        std::cout << "     " << (i + 1) << ". " << allKeys[i] 
                  << " = " << config.getString(allKeys[i], "[非字符串类型]") << std::endl;
    }
    
    // 检查键是否存在
    std::cout << "\n   键存在检查:" << std::endl;
    std::cout << "     'server.host' 存在: " << (config.hasKey("server.host") ? "是" : "否") << std::endl;
    std::cout << "     'nonexistent.key' 存在: " << (config.hasKey("nonexistent.key") ? "是" : "否") << std::endl;
    
    // 7. 展示类型安全
    std::cout << "\n7. 类型安全演示:" << std::endl;
    
    // 添加不同类型的配置
    config.setString("demo.string_value", "hello world");
    config.setInt("demo.int_value", 42);
    config.setDouble("demo.double_value", 3.14159);
    config.setBool("demo.bool_value", true);
    
    std::vector<std::string> items = {"item1", "item2", "item3"};
    config.setArray("demo.array_value", items);
    
    std::cout << "   字符串值: " << config.getString("demo.string_value") << std::endl;
    std::cout << "   整数值: " << config.getInt("demo.int_value") << std::endl;
    std::cout << "   浮点值: " << config.getDouble("demo.double_value") << std::endl;
    std::cout << "   布尔值: " << (config.getBool("demo.bool_value") ? "true" : "false") << std::endl;
    
    auto demoArray = config.getArray("demo.array_value");
    std::cout << "   数组值: [";
    for (size_t i = 0; i < demoArray.size(); ++i) {
        if (i > 0) std::cout << ", ";
        std::cout << "\"" << demoArray[i] << "\"";
    }
    std::cout << "]" << std::endl;
    
    std::cout << "\n=== 演示完成 ===" << std::endl;
}

int main() {
    std::cout << "配置管理系统演示程序" << std::endl;
    std::cout << "作者: C++服务器项目团队" << std::endl;
    std::cout << "版本: 1.0.0" << std::endl;
    
    try {
        demonstrateConfigManager();
    } catch (const std::exception& e) {
        std::cerr << "演示过程中发生异常: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
