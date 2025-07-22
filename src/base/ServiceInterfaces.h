#pragma once

#include "ServiceContainer.h"
#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include <string>
#include <vector>
#include <future>

namespace service {

/**
 * @brief 认证服务接口
 */
class IAuthService : public IService {
public:
    /**
     * @brief 认证结果
     */
    struct AuthResult {
        bool success;
        std::string message;
        std::string token;
        std::string userId;
        int expiresIn; // 秒
    };
    
    /**
     * @brief 用户信息
     */
    struct UserInfo {
        std::string id;
        std::string username;
        std::string email;
        std::vector<std::string> roles;
        std::unordered_map<std::string, std::string> metadata;
    };
    
    /**
     * @brief 认证用户
     * @param username 用户名
     * @param password 密码
     * @return 认证结果
     */
    virtual AuthResult authenticate(const std::string& username, const std::string& password) = 0;
    
    /**
     * @brief 验证token
     * @param token 认证token
     * @return 用户信息，如果token无效返回nullptr
     */
    virtual std::shared_ptr<UserInfo> validateToken(const std::string& token) = 0;
    
    /**
     * @brief 刷新token
     * @param token 旧token
     * @return 新的认证结果
     */
    virtual AuthResult refreshToken(const std::string& token) = 0;
    
    /**
     * @brief 注销
     * @param token 认证token
     * @return 是否成功
     */
    virtual bool logout(const std::string& token) = 0;
};

/**
 * @brief 日志服务接口
 */
class ILogService : public IService {
public:
    /**
     * @brief 日志级别
     */
    enum class LogLevel {
        Trace,
        Debug,
        Info,
        Warning,
        Error,
        Critical
    };
    
    /**
     * @brief 记录日志
     * @param level 日志级别
     * @param message 消息
     * @param category 分类（可选）
     */
    virtual void log(LogLevel level, const std::string& message, 
                    const std::string& category = "") = 0;
    
    /**
     * @brief 记录请求日志
     * @param request HTTP请求
     * @param response HTTP响应
     * @param processingTime 处理时间（毫秒）
     */
    virtual void logRequest(const HttpRequest& request, const HttpResponse& response,
                           int processingTime) = 0;
};

/**
 * @brief 缓存服务接口
 */
class ICacheService : public IService {
public:
    /**
     * @brief 设置缓存
     * @param key 键
     * @param value 值
     * @param ttlSeconds 过期时间（秒），0表示永不过期
     * @return 是否成功
     */
    virtual bool set(const std::string& key, const std::string& value, int ttlSeconds = 0) = 0;
    
    /**
     * @brief 获取缓存
     * @param key 键
     * @return 值，如果不存在返回空字符串
     */
    virtual std::string get(const std::string& key) = 0;
    
    /**
     * @brief 删除缓存
     * @param key 键
     * @return 是否成功
     */
    virtual bool remove(const std::string& key) = 0;
    
    /**
     * @brief 检查键是否存在
     * @param key 键
     * @return 是否存在
     */
    virtual bool exists(const std::string& key) = 0;
    
    /**
     * @brief 清空所有缓存
     * @return 是否成功
     */
    virtual bool clear() = 0;
    
    /**
     * @brief 获取缓存统计信息
     */
    virtual std::unordered_map<std::string, std::string> getStats() = 0;
};

/**
 * @brief 数据库服务接口
 */
class IDatabaseService : public IService {
public:
    /**
     * @brief 查询结果
     */
    using QueryResult = std::vector<std::unordered_map<std::string, std::string>>;
    
    /**
     * @brief 执行查询
     * @param sql SQL语句
     * @param parameters 参数
     * @return 查询结果
     */
    virtual QueryResult query(const std::string& sql, 
                             const std::vector<std::string>& parameters = {}) = 0;
    
    /**
     * @brief 执行更新操作（INSERT、UPDATE、DELETE）
     * @param sql SQL语句
     * @param parameters 参数
     * @return 受影响的行数
     */
    virtual int execute(const std::string& sql, 
                       const std::vector<std::string>& parameters = {}) = 0;
    
    /**
     * @brief 开始事务
     * @return 事务ID
     */
    virtual std::string beginTransaction() = 0;
    
    /**
     * @brief 提交事务
     * @param transactionId 事务ID
     * @return 是否成功
     */
    virtual bool commit(const std::string& transactionId) = 0;
    
    /**
     * @brief 回滚事务
     * @param transactionId 事务ID
     * @return 是否成功
     */
    virtual bool rollback(const std::string& transactionId) = 0;
};

/**
 * @brief 配置服务接口
 */
class IConfigService : public IService {
public:
    /**
     * @brief 获取配置值
     * @param key 配置键
     * @param defaultValue 默认值
     * @return 配置值
     */
    virtual std::string getValue(const std::string& key, const std::string& defaultValue = "") = 0;
    
    /**
     * @brief 获取整数配置值
     * @param key 配置键
     * @param defaultValue 默认值
     * @return 配置值
     */
    virtual int getInt(const std::string& key, int defaultValue = 0) = 0;
    
    /**
     * @brief 获取布尔配置值
     * @param key 配置键
     * @param defaultValue 默认值
     * @return 配置值
     */
    virtual bool getBool(const std::string& key, bool defaultValue = false) = 0;
    
    /**
     * @brief 获取浮点配置值
     * @param key 配置键
     * @param defaultValue 默认值
     * @return 配置值
     */
    virtual double getDouble(const std::string& key, double defaultValue = 0.0) = 0;
    
    /**
     * @brief 设置配置值
     * @param key 配置键
     * @param value 配置值
     * @return 是否成功
     */
    virtual bool setValue(const std::string& key, const std::string& value) = 0;
    
    /**
     * @brief 重新加载配置
     * @return 是否成功
     */
    virtual bool reload() = 0;
    
    /**
     * @brief 保存配置到文件
     * @param filePath 文件路径（可选，使用默认路径）
     * @return 是否成功
     */
    virtual bool save(const std::string& filePath = "") = 0;
};

/**
 * @brief 业务服务接口（扩展原有的BusinessService）
 */
class IBusinessService : public IService {
public:
    /**
     * @brief 处理业务请求
     * @param request HTTP请求
     * @param response HTTP响应
     * @return 处理是否成功
     */
    virtual bool handleRequest(const HttpRequest& request, HttpResponse& response) = 0;
    
    /**
     * @brief 异步处理业务请求
     * @param request HTTP请求
     * @param response HTTP响应
     * @return future对象，用于获取处理结果
     */
    virtual std::future<bool> handleRequestAsync(const HttpRequest& request, HttpResponse& response) {
        // 默认实现：在新线程中执行同步处理
        auto promise = std::make_shared<std::promise<bool>>();
        auto future = promise->get_future();
        
        std::thread([this, request, &response, promise]() {
            try {
                bool result = handleRequest(request, response);
                promise->set_value(result);
            } catch (...) {
                promise->set_exception(std::current_exception());
            }
        }).detach();
        
        return future;
    }
    
    /**
     * @brief 获取服务支持的路径
     * @return 支持的HTTP路径列表
     */
    virtual std::vector<std::string> getSupportedPaths() const = 0;
    
    /**
     * @brief 获取服务支持的HTTP方法
     * @return 支持的HTTP方法列表
     */
    virtual std::vector<std::string> getSupportedMethods() const = 0;
};

} // namespace service
