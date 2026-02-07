#include "DatabaseService.h"
#include "StructuredLogger.h"
#include "TraceContext.h"
#include <sstream>
#include <stdexcept>

namespace base {

// =================================================================
// DatabaseConnection Implementation
// =================================================================

DatabaseConnection::DatabaseConnection(std::unique_ptr<pqxx::connection> conn)
    : connection_(std::move(conn))
    , lastUsed_(std::chrono::steady_clock::now()) {
}

bool DatabaseConnection::isValid() const {
    try {
        return connection_ && connection_->is_open();
    } catch (const std::exception& e) {
        LOG_WARN_JSON("Database connection validity check failed", {
            {"error", e.what()},
            {"component", "DatabaseConnection"}
        });
        return false;
    }
}

pqxx::result DatabaseConnection::execute(const std::string& sql) {
    if (!isValid()) {
        throw std::runtime_error("Database connection is not valid");
    }

    lastUsed_ = std::chrono::steady_clock::now();
    
    try {
        pqxx::work txn(*connection_);
        auto result = txn.exec(sql);
        txn.commit();
        
        nlohmann::json logFields = {
            {"sql_length", sql.length()},
            {"result_rows", result.size()},
            {"trace_id", TraceContext::getTraceId()},
            {"component", "DatabaseConnection"}
        };
        LOG_DEBUG_JSON("Database query executed successfully", logFields);
        
        return result;
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"error", e.what()},
            {"sql_length", sql.length()},
            {"trace_id", TraceContext::getTraceId()},
            {"component", "DatabaseConnection"}
        };
        LOG_ERROR_JSON("Database query execution failed", errorFields);
        throw;
    }
}

std::unique_ptr<pqxx::work> DatabaseConnection::beginTransaction() {
    if (!isValid()) {
        throw std::runtime_error("Database connection is not valid");
    }

    lastUsed_ = std::chrono::steady_clock::now();
    return std::make_unique<pqxx::work>(*connection_);
}

pqxx::result DatabaseConnection::execParams(const std::string& sql, const std::vector<std::string>& params) {
    if (!isValid()) {
        throw std::runtime_error("Database connection is not valid");
    }

    lastUsed_ = std::chrono::steady_clock::now();
    
    try {
        pqxx::work txn(*connection_);
        
        // Convert vector<string> to pqxx::params
        pqxx::params pqParams;
        for (const auto& param : params) {
            pqParams.append(param);
        }
        
        auto result = txn.exec_params(sql, pqParams);
        txn.commit();
        
        nlohmann::json logFields = {
            {"sql_length", sql.length()},            {"param_count", params.size()},            {"result_rows", result.size()},            {"trace_id", TraceContext::getTraceId()},            {"component", "DatabaseConnection"}
        };
        LOG_DEBUG_JSON("Database parameterized query executed successfully", logFields);
        
        return result;
    } catch (const std::exception& e) {
        nlohmann::json errorFields = {
            {"error", e.what()},            {"sql_length", sql.length()},            {"param_count", params.size()},            {"trace_id", TraceContext::getTraceId()},            {"component", "DatabaseConnection"}
        };
        LOG_ERROR_JSON("Database parameterized query execution failed", errorFields);
        throw;
    }
}

// =================================================================
// DatabaseConnectionPool Implementation
// =================================================================

DatabaseConnectionPool::DatabaseConnectionPool(const ::Config& config)
    : maxPoolSize_(config.getDatabaseConfig()["pool_size"].get<int>())
    , connectionTimeout_(config.getDatabaseConfig()["connection_timeout"].get<int>())
    , activeConnections_(0)
    , totalConnections_(0) {
    
    // 构建连接字符串
    auto dbConfig = config.getDatabaseConfig();
    std::ostringstream connStr;
    connStr << "host=" << dbConfig["host"].get<std::string>()
            << " port=" << dbConfig["port"].get<int>()
            << " dbname=" << dbConfig["name"].get<std::string>()
            << " user=" << dbConfig["user"].get<std::string>()
            << " password=" << dbConfig["password"].get<std::string>();
    
    connectionString_ = connStr.str();

    // 初始化连接池 - 创建初始连接
    try {
        int initialSize = std::min(2, maxPoolSize_); // 初始创建2个连接
        for (int i = 0; i < initialSize; ++i) {
            auto conn = createConnection();
            if (conn) {
                availableConnections_.push(conn);
                totalConnections_++;
            }
        }
        
        LOG_INFO_JSON("Database connection pool initialized", {
            {"max_pool_size", maxPoolSize_},
            {"initial_connections", totalConnections_},
            {"connection_timeout", connectionTimeout_},
            {"component", "DatabaseConnectionPool"}
        });
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to initialize database connection pool", {
            {"error", e.what()},
            {"max_pool_size", maxPoolSize_},
            {"component", "DatabaseConnectionPool"}
        });
        throw;
    }
}

DatabaseConnectionPool::~DatabaseConnectionPool() {
    std::lock_guard<std::mutex> lock(poolMutex_);
    
    // 清空连接池
    while (!availableConnections_.empty()) {
        availableConnections_.pop();
    }
    
    LOG_INFO_JSON("Database connection pool destroyed", {
        {"total_connections_created", totalConnections_},
        {"component", "DatabaseConnectionPool"}
    });
}

std::shared_ptr<DatabaseConnection> DatabaseConnectionPool::getConnection(int timeoutMs) {
    std::unique_lock<std::mutex> lock(poolMutex_);
    
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    
    // 等待可用连接或创建新连接
    while (availableConnections_.empty() && totalConnections_ >= maxPoolSize_) {
        if (poolCondition_.wait_until(lock, deadline) == std::cv_status::timeout) {
            LOG_WARN_JSON("Database connection pool timeout", {
                {"timeout_ms", timeoutMs},
                {"active_connections", activeConnections_},
                {"total_connections", totalConnections_},
                {"max_pool_size", maxPoolSize_},
                {"component", "DatabaseConnectionPool"}
            });
            return nullptr;
        }
    }
    
    std::shared_ptr<DatabaseConnection> conn;
    
    if (!availableConnections_.empty()) {
        // 从池中获取连接
        conn = availableConnections_.front();
        availableConnections_.pop();
        
        // 验证连接有效性
        if (!validateConnection(conn)) {
            totalConnections_--;
            conn = createConnection();
            if (conn) {
                totalConnections_++;
            }
        }
    } else if (totalConnections_ < maxPoolSize_) {
        // 创建新连接
        conn = createConnection();
        if (conn) {
            totalConnections_++;
        }
    }
    
    if (conn) {
        activeConnections_++;
        LOG_DEBUG_JSON("Database connection acquired", {
            {"active_connections", activeConnections_},
            {"total_connections", totalConnections_},
            {"available_connections", availableConnections_.size()},
            {"component", "DatabaseConnectionPool"}
        });
    }
    
    return conn;
}

void DatabaseConnectionPool::returnConnection(std::shared_ptr<DatabaseConnection> conn) {
    if (!conn) return;
    
    std::lock_guard<std::mutex> lock(poolMutex_);
    
    if (validateConnection(conn)) {
        availableConnections_.push(conn);
        LOG_DEBUG_JSON("Database connection returned to pool", {
            {"active_connections", activeConnections_ - 1},
            {"available_connections", availableConnections_.size()},
            {"component", "DatabaseConnectionPool"}
        });
    } else {
        totalConnections_--;
        LOG_DEBUG_JSON("Invalid database connection discarded", {
            {"total_connections", totalConnections_},
            {"component", "DatabaseConnectionPool"}
        });
    }
    
    activeConnections_--;
    poolCondition_.notify_one();
}

nlohmann::json DatabaseConnectionPool::getStatus() const {
    std::lock_guard<std::mutex> lock(poolMutex_);
    
    return nlohmann::json{
        {"max_pool_size", maxPoolSize_},
        {"total_connections", totalConnections_},
        {"active_connections", activeConnections_},
        {"available_connections", availableConnections_.size()},
        {"connection_timeout", connectionTimeout_}
    };
}

std::shared_ptr<DatabaseConnection> DatabaseConnectionPool::createConnection() {
    try {
        auto pqxxConn = std::make_unique<pqxx::connection>(connectionString_);
        
        if (!pqxxConn->is_open()) {
            LOG_ERROR_JSON("Failed to open database connection", {
                {"connection_string_length", connectionString_.length()},
                {"component", "DatabaseConnectionPool"}
            });
            return nullptr;
        }
        
        auto conn = std::make_shared<DatabaseConnection>(std::move(pqxxConn));
        
        LOG_DEBUG_JSON("New database connection created", {
            {"component", "DatabaseConnectionPool"}
        });
        
        return conn;
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to create database connection", {
            {"error", e.what()},
            {"component", "DatabaseConnectionPool"}
        });
        return nullptr;
    }
}

bool DatabaseConnectionPool::validateConnection(std::shared_ptr<DatabaseConnection> conn) {
    if (!conn) return false;
    
    try {
        return conn->isValid();
    } catch (const std::exception& e) {
        LOG_WARN_JSON("Database connection validation failed", {
            {"error", e.what()},
            {"component", "DatabaseConnectionPool"}
        });
        return false;
    }
}

// =================================================================
// DatabaseService Implementation
// =================================================================

DatabaseService::DatabaseService(const ::Config& config) {
    try {
        connectionPool_ = std::make_unique<DatabaseConnectionPool>(config);
        
        LOG_INFO_JSON("DatabaseService initialized successfully", {
            {"component", "DatabaseService"}
        });
    } catch (const std::exception& e) {
        LOG_ERROR_JSON("Failed to initialize DatabaseService", {
            {"error", e.what()},
            {"component", "DatabaseService"}
        });
        throw;
    }
}

nlohmann::json DatabaseService::executeQuery(const std::string& sql) {
    auto traceId = TraceContext::getTraceId();
    
    nlohmann::json logFields = {
        {"sql_length", sql.length()},
        {"trace_id", traceId},
        {"component", "DatabaseService"}
    };
    LOG_DEBUG_JSON("Executing database query", logFields);
    
    auto conn = connectionPool_->getConnection();
    if (!conn) {
        throw std::runtime_error("Failed to get database connection from pool");
    }
    
    try {
        auto result = conn->execute(sql);
        
        // 将结果转换为JSON
        nlohmann::json jsonResult = nlohmann::json::array();
        
        for (const auto& row : result) {
            nlohmann::json jsonRow = nlohmann::json::object();
            for (size_t i = 0; i < row.size(); ++i) {
                std::string fieldName = result.column_name(i);
                if (row[i].is_null()) {
                    jsonRow[fieldName] = nullptr;
                } else {
                    jsonRow[fieldName] = row[i].c_str();
                }
            }
            jsonResult.push_back(jsonRow);
        }
        
        connectionPool_->returnConnection(conn);
        
        nlohmann::json successFields = {
            {"result_rows", jsonResult.size()},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        };
        LOG_DEBUG_JSON("Database query executed successfully", successFields);
        
        return jsonResult;
    } catch (const std::exception& e) {
        connectionPool_->returnConnection(conn);
        
        nlohmann::json errorFields = {
            {"error", e.what()},
            {"sql_length", sql.length()},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        };
        LOG_ERROR_JSON("Database query execution failed", errorFields);
        throw;
    }
}

nlohmann::json DatabaseService::executeQuery(const std::string& sql, const std::vector<std::string>& params) {
    auto traceId = TraceContext::getTraceId();
    
    nlohmann::json logFields = {
        {"sql_length", sql.length()},
        {"param_count", params.size()},
        {"trace_id", traceId},
        {"component", "DatabaseService"}
    };
    LOG_DEBUG_JSON("Executing database query with params", logFields);
    
    auto conn = connectionPool_->getConnection();
    if (!conn) {
        throw std::runtime_error("Failed to get database connection from pool");
    }
    
    try {
        auto result = conn->execParams(sql, params);
        
        // 将结果转换为JSON
        nlohmann::json jsonResult = nlohmann::json::array();
        
        for (const auto& row : result) {
            nlohmann::json jsonRow = nlohmann::json::object();
            for (size_t i = 0; i < row.size(); ++i) {
                std::string fieldName = result.column_name(i);
                if (row[i].is_null()) {
                    jsonRow[fieldName] = nullptr;
                } else {
                    jsonRow[fieldName] = row[i].c_str();
                }
            }
            jsonResult.push_back(jsonRow);
        }
        
        connectionPool_->returnConnection(conn);
        
        nlohmann::json successFields = {
            {"result_rows", jsonResult.size()},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        };
        LOG_DEBUG_JSON("Database query with params executed successfully", successFields);
        
        return jsonResult;
    } catch (const std::exception& e) {
        connectionPool_->returnConnection(conn);
        
        nlohmann::json errorFields = {
            {"error", e.what()},
            {"sql_length", sql.length()},
            {"param_count", params.size()},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        };
        LOG_ERROR_JSON("Database query with params execution failed", errorFields);
        throw;
    }
}

int DatabaseService::executeUpdate(const std::string& sql) {
    auto traceId = TraceContext::getTraceId();
    
    nlohmann::json logFields = {
        {"sql_length", sql.length()},
        {"trace_id", traceId},
        {"component", "DatabaseService"}
    };
    LOG_DEBUG_JSON("Executing database update", logFields);
    
    auto conn = connectionPool_->getConnection();
    if (!conn) {
        throw std::runtime_error("Failed to get database connection from pool");
    }
    
    try {
        auto result = conn->execute(sql);
        int affectedRows = result.affected_rows();
        
        connectionPool_->returnConnection(conn);
        
        nlohmann::json successFields = {
            {"affected_rows", affectedRows},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        };
        LOG_DEBUG_JSON("Database update executed successfully", successFields);
        
        return affectedRows;
    } catch (const std::exception& e) {
        connectionPool_->returnConnection(conn);
        
        nlohmann::json errorFields = {
            {"error", e.what()},
            {"sql_length", sql.length()},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        };
        LOG_ERROR_JSON("Database update execution failed", errorFields);
        throw;
    }
}

int DatabaseService::executeUpdate(const std::string& sql, const std::vector<std::string>& params) {
    auto traceId = TraceContext::getTraceId();
    
    nlohmann::json logFields = {
        {"sql_length", sql.length()},
        {"param_count", params.size()},
        {"trace_id", traceId},
        {"component", "DatabaseService"}
    };
    LOG_DEBUG_JSON("Executing database update with params", logFields);
    
    auto conn = connectionPool_->getConnection();
    if (!conn) {
        throw std::runtime_error("Failed to get database connection from pool");
    }
    
    try {
        auto result = conn->execParams(sql, params);
        int affectedRows = result.affected_rows();
        
        connectionPool_->returnConnection(conn);
        
        nlohmann::json successFields = {
            {"affected_rows", affectedRows},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        };
        LOG_DEBUG_JSON("Database update with params executed successfully", successFields);
        
        return affectedRows;
    } catch (const std::exception& e) {
        connectionPool_->returnConnection(conn);
        
        nlohmann::json errorFields = {
            {"error", e.what()},
            {"sql_length", sql.length()},
            {"param_count", params.size()},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        };
        LOG_ERROR_JSON("Database update with params execution failed", errorFields);
        throw;
    }
}

bool DatabaseService::executeTransaction(const std::vector<std::string>& operations) {
    auto traceId = TraceContext::getTraceId();
    
    nlohmann::json logFields = {
        {"operations_count", operations.size()},
        {"trace_id", traceId},
        {"component", "DatabaseService"}
    };
    LOG_DEBUG_JSON("Executing database transaction", logFields);
    
    auto conn = connectionPool_->getConnection();
    if (!conn) {
        throw std::runtime_error("Failed to get database connection from pool");
    }
    
    try {
        auto txn = conn->beginTransaction();
        
        for (const auto& sql : operations) {
            txn->exec(sql);
        }
        
        txn->commit();
        connectionPool_->returnConnection(conn);
        
        LOG_INFO_JSON("Database transaction completed successfully", {
            {"operations_count", operations.size()},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        });
        
        return true;
    } catch (const std::exception& e) {
        connectionPool_->returnConnection(conn);
        
        LOG_ERROR_JSON("Database transaction failed", {
            {"error", e.what()},
            {"operations_count", operations.size()},
            {"trace_id", traceId},
            {"component", "DatabaseService"}
        });
        return false;
    }
}

nlohmann::json DatabaseService::getStatus() {
    nlohmann::json status;
    status["service"] = "DatabaseService";
    status["connection_pool"] = connectionPool_->getStatus();
    status["status"] = "operational";
    return status;
}

} // namespace base
