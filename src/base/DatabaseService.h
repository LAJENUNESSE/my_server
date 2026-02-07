#pragma once

#include "Config.h"
#include "StructuredLogger.h"
#include <pqxx/pqxx>
#include <memory>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <string>
#include <chrono>

namespace base {

/**
 * @brief 数据库连接包装类
 * 
 * 对pqxx::connection的封装，提供RAII资源管理
 */
class DatabaseConnection {
public:
    explicit DatabaseConnection(std::unique_ptr<pqxx::connection> conn);
    ~DatabaseConnection() = default;

    // 禁止拷贝，允许移动
    DatabaseConnection(const DatabaseConnection&) = delete;
    DatabaseConnection& operator=(const DatabaseConnection&) = delete;
    DatabaseConnection(DatabaseConnection&&) = default;
    DatabaseConnection& operator=(DatabaseConnection&&) = default;

    /**
     * @brief 获取原始连接对象
     * @return pqxx连接的引用
     */
    pqxx::connection& getConnection() { return *connection_; }

    /**
     * @brief 检查连接是否有效
     * @return true if connection is valid
     */
    bool isValid() const;

    /**
     * @brief 执行查询并返回结果
     * @param sql SQL查询语句
     * @return 查询结果
     */
    pqxx::result execute(const std::string& sql);

    /**
     * @brief 执行带参数的查询
     * @param sql SQL查询语句
     * @param params 参数列表
     * @return 查询结果
     */
    pqxx::result execParams(const std::string& sql, const std::vector<std::string>& params);

    /**
     * @brief 开始事务
     * @return 事务对象
     */
    std::unique_ptr<pqxx::work> beginTransaction();

private:
    std::unique_ptr<pqxx::connection> connection_;
    std::chrono::steady_clock::time_point lastUsed_;
};

/**
 * @brief 数据库连接池
 * 
 * 管理一组数据库连接，提供连接的获取和归还功能
 */
class DatabaseConnectionPool {
public:
    explicit DatabaseConnectionPool(const ::Config& config);
    ~DatabaseConnectionPool();

    // 禁止拷贝和移动
    DatabaseConnectionPool(const DatabaseConnectionPool&) = delete;
    DatabaseConnectionPool& operator=(const DatabaseConnectionPool&) = delete;
    DatabaseConnectionPool(DatabaseConnectionPool&&) = delete;
    DatabaseConnectionPool& operator=(DatabaseConnectionPool&&) = delete;

    /**
     * @brief 获取数据库连接
     * @param timeoutMs 超时时间（毫秒）
     * @return 数据库连接智能指针，如果超时返回nullptr
     */
    std::shared_ptr<DatabaseConnection> getConnection(int timeoutMs = 30000);

    /**
     * @brief 归还数据库连接
     * @param conn 要归还的连接
     */
    void returnConnection(std::shared_ptr<DatabaseConnection> conn);

    /**
     * @brief 获取连接池状态
     * @return 包含连接池状态信息的JSON对象
     */
    nlohmann::json getStatus() const;

private:
    std::string connectionString_;
    int maxPoolSize_;
    int connectionTimeout_;
    
    mutable std::mutex poolMutex_;
    std::condition_variable poolCondition_;
    std::queue<std::shared_ptr<DatabaseConnection>> availableConnections_;
    int activeConnections_;
    int totalConnections_;

    /**
     * @brief 创建新的数据库连接
     * @return 新的数据库连接
     */
    std::shared_ptr<DatabaseConnection> createConnection();

    /**
     * @brief 验证连接有效性
     * @param conn 要验证的连接
     * @return true if connection is valid
     */
    bool validateConnection(std::shared_ptr<DatabaseConnection> conn);
};

/**
 * @brief 数据库服务接口
 * 
 * 提供数据库操作的高级接口
 */
class IDatabaseService {
public:
    virtual ~IDatabaseService() = default;

    /**
     * @brief 执行查询
     * @param sql SQL查询语句
     * @return 查询结果的JSON表示
     */
    virtual nlohmann::json executeQuery(const std::string& sql) = 0;

    /**
     * @brief 执行带参数的查询
     * @param sql SQL查询语句（使用$1, $2等占位符）
     * @param params 参数列表
     * @return 查询结果的JSON表示
     */
    virtual nlohmann::json executeQuery(const std::string& sql, const std::vector<std::string>& params) = 0;

    /**
     * @brief 执行更新操作
     * @param sql SQL更新语句
     * @return 受影响的行数
     */
    virtual int executeUpdate(const std::string& sql) = 0;

    /**
     * @brief 执行带参数的更新操作
     * @param sql SQL更新语句（使用$1, $2等占位符）
     * @param params 参数列表
     * @return 受影响的行数
     */
    virtual int executeUpdate(const std::string& sql, const std::vector<std::string>& params) = 0;

    /**
     * @brief 执行事务
     * @param operations 事务中要执行的操作列表
     * @return true if transaction successful
     */
    virtual bool executeTransaction(const std::vector<std::string>& operations) = 0;

    /**
     * @brief 获取服务状态
     * @return 服务状态信息
     */
    virtual nlohmann::json getStatus() = 0;
};

/**
 * @brief 数据库服务实现
 */
class DatabaseService : public IDatabaseService {

public:
    explicit DatabaseService(const ::Config& config);
    ~DatabaseService() = default;

    // 禁止拷贝和移动
    DatabaseService(const DatabaseService&) = delete;
    DatabaseService& operator=(const DatabaseService&) = delete;
    DatabaseService(DatabaseService&&) = delete;
    DatabaseService& operator=(DatabaseService&&) = delete;

    nlohmann::json executeQuery(const std::string& sql) override;
    nlohmann::json executeQuery(const std::string& sql, const std::vector<std::string>& params) override;
    int executeUpdate(const std::string& sql) override;
    int executeUpdate(const std::string& sql, const std::vector<std::string>& params) override;
    bool executeTransaction(const std::vector<std::string>& operations) override;
    nlohmann::json getStatus() override;

private:
    std::unique_ptr<DatabaseConnectionPool> connectionPool_;
};

} // namespace base
