# 企业级增强设计文档

## 概述

本设计文档概述了将现有C++ HTTP服务器转换为企业级解决方案的架构。设计重点关注模块化、性能、安全性和可维护性，同时保留现有的Reactor模式和事件驱动架构。

## Architecture

### High-Level Architecture

```mermaid
graph TB
    Client[Client Requests] --> LB[Load Balancer/Reverse Proxy]
    LB --> MW[Middleware Pipeline]
    MW --> Auth[Authentication Middleware]
    MW --> Rate[Rate Limiting Middleware]
    MW --> Sec[Security Middleware]
    MW --> Cache[Cache Middleware]
    MW --> Router[HTTP Router]
    Router --> Handler[Request Handlers]
    Handler --> DB[Database Pool]
    Handler --> FileS[File System]
    Handler --> WS[WebSocket Manager]
    
    subgraph "Monitoring & Logging"
        Metrics[Metrics Collector]
        Logger[Structured Logger]
        Health[Health Monitor]
    end
    
    MW --> Metrics
    Handler --> Metrics
    Handler --> Logger
```

### Core Components Enhancement

#### 1. Middleware System Architecture

```cpp
// 中间件基础接口
class Middleware {
public:
    virtual ~Middleware() = default;
    virtual bool process(const HttpRequest& req, HttpResponse* resp, std::function<void()> next) = 0;
    virtual int priority() const { return 0; } // 数字越小优先级越高
    virtual std::string name() const = 0;  // 中间件名称，用于调试和日志
};

// 中间件管理器
class MiddlewareManager {
private:
    std::vector<std::unique_ptr<Middleware>> middlewares_;
    
public:
    void addMiddleware(std::unique_ptr<Middleware> middleware);
    void processRequest(const HttpRequest& req, HttpResponse* resp, 
                       const std::function<void()>& final_handler);
    
private:
    // 中间件优先级冲突处理：
    // 1. 如果优先级相同，按注册顺序执行
    // 2. 可选：抛出异常禁止重复优先级
    void sortMiddlewares();
    void validatePriorities();  // 检查优先级冲突
};
```

#### 2. Enhanced Security Layer

```cpp
// JWT Authentication
class JWTManager {
private:
    std::string secret_key_;
    std::chrono::seconds default_expiry_;
    
public:
    struct Claims {
        std::string user_id;
        std::vector<std::string> roles;
        std::chrono::system_clock::time_point expires_at;
    };
    
    std::string generateToken(const Claims& claims);
    std::optional<Claims> validateToken(const std::string& token);
};

// Security middleware
class SecurityMiddleware : public Middleware {
private:
    std::regex xss_patterns_;
    std::regex sql_injection_patterns_;
    std::unordered_set<std::string> csrf_tokens_;
    
public:
    bool process(const HttpRequest& req, HttpResponse* resp, 
                std::function<void()> next) override;
private:
    bool validateCSRF(const HttpRequest& req);
    bool detectXSS(const std::string& input);
    bool detectSQLInjection(const std::string& input);
};
```

## Components and Interfaces

### 1. 增强配置系统

```cpp
class ConfigManager {
public:
    struct ServerConfig {
        uint16_t port = 8080;
        int thread_count = std::thread::hardware_concurrency();
        bool enable_ssl = false;
        std::string ssl_cert_path;
        std::string ssl_key_path;
    };
    
    struct SecurityConfig {
        bool enable_csrf_protection = true;
        bool enable_xss_protection = true;
        std::string jwt_secret;  // 从环境变量 JWT_SECRET 读取
        std::chrono::seconds jwt_expiry{3600};
    };
    
    struct CacheConfig {
        size_t max_memory_mb = 100;
        std::chrono::seconds default_ttl{300};
        bool enable_compression = true;
        std::chrono::seconds cleanup_interval{30};  // 缓存清理间隔
    };
    
    struct DatabaseConfig {
        std::string connection_string;
        int pool_size = 10;
        std::chrono::seconds connection_timeout{30};
        std::chrono::seconds health_check_interval{60};  // 连接健康检查间隔
    };
    
private:
    ServerConfig server_config_;
    SecurityConfig security_config_;
    CacheConfig cache_config_;
    DatabaseConfig db_config_;
    
public:
    static ConfigManager& instance();
    
    // 配置加载优先级：
    // 1. 默认配置（代码中定义）
    // 2. JSON 配置文件
    // 3. 环境变量（优先级最高，会覆盖前两者）
    void loadFromFile(const std::string& config_file);
    void loadFromEnvironment();
    void loadAll(const std::string& config_file);  // 按优先级加载所有配置
    
    const ServerConfig& server() const { return server_config_; }
    const SecurityConfig& security() const { return security_config_; }
    const CacheConfig& cache() const { return cache_config_; }
    const DatabaseConfig& database() const { return db_config_; }
    
private:
    // JWT密钥管理
    std::string loadJWTSecret();
    void validateConfiguration();
};
```

### 2. Advanced Caching System

```cpp
template<typename Key, typename Value>
class LRUCache {
private:
    struct CacheEntry {
        Value value;
        std::chrono::steady_clock::time_point expires_at;
        typename std::list<Key>::iterator lru_iter;
    };
    
    std::unordered_map<Key, CacheEntry> cache_;
    std::list<Key> lru_list_;
    size_t max_size_;
    mutable std::shared_mutex mutex_;
    
public:
    LRUCache(size_t max_size) : max_size_(max_size) {}
    
    void put(const Key& key, const Value& value, std::chrono::seconds ttl);
    std::optional<Value> get(const Key& key);
    void evictExpired();
    size_t size() const;
    void clear();
    
    // 惰性删除：在get时检查是否过期
    bool isExpired(const CacheEntry& entry) const;
};

class CacheManager {
private:
    LRUCache<std::string, std::string> string_cache_;
    LRUCache<std::string, std::vector<uint8_t>> binary_cache_;
    std::thread cleanup_thread_;
    std::atomic<bool> running_;
    std::chrono::seconds cleanup_interval_;  // 清理间隔
    
public:
    CacheManager(size_t max_entries, std::chrono::seconds cleanup_interval = std::chrono::seconds{30});
    ~CacheManager();
    
    void put(const std::string& key, const std::string& value, 
             std::chrono::seconds ttl = std::chrono::seconds{300});
    std::optional<std::string> get(const std::string& key);
    void invalidate(const std::string& key);
    void clear();
    
private:
    // 缓存清理策略：
    // 1. 惰性删除：在get操作时检查过期
    // 2. 定期清理：每30秒清理一次过期项
    // 3. 内存压力清理：当达到最大容量时触发LRU清理
    void cleanupExpiredEntries();
    void startCleanupThread();
};
```

### 3. Database Connection Pool

```cpp
class DatabaseConnection {
public:
    virtual ~DatabaseConnection() = default;
    virtual bool isValid() const = 0;
    virtual void reset() = 0;
    virtual bool execute(const std::string& query) = 0;
    virtual std::unique_ptr<ResultSet> query(const std::string& sql) = 0;
};

class ConnectionPool {
private:
    std::queue<std::unique_ptr<DatabaseConnection>> available_connections_;
    std::unordered_set<DatabaseConnection*> active_connections_;
    std::mutex mutex_;
    std::condition_variable condition_;
    std::string connection_string_;
    size_t max_connections_;
    std::chrono::seconds timeout_;
    std::thread health_check_thread_;  // 健康检查线程
    std::atomic<bool> running_;
    
public:
    ConnectionPool(const std::string& connection_string, 
                   size_t max_connections, 
                   std::chrono::seconds timeout);
    ~ConnectionPool();
    
    class ConnectionGuard {
    private:
        ConnectionPool* pool_;
        std::unique_ptr<DatabaseConnection> connection_;
        
    public:
        ConnectionGuard(ConnectionPool* pool, std::unique_ptr<DatabaseConnection> conn);
        ~ConnectionGuard();
        DatabaseConnection* operator->() { return connection_.get(); }
        DatabaseConnection& operator*() { return *connection_; }
    };
    
    ConnectionGuard getConnection();
    void returnConnection(std::unique_ptr<DatabaseConnection> conn);
    
private:
    // 数据库连接故障恢复策略：
    // 1. 获取连接前执行健康检查（SELECT 1 或 ping）
    // 2. 捕获异常后标记连接为invalid并重建
    // 3. 定期健康检查线程检测所有连接状态
    bool isConnectionHealthy(DatabaseConnection* conn);
    void recreateConnection(std::unique_ptr<DatabaseConnection>& conn);
    void startHealthCheckThread();
    void performHealthCheck();
};
```

### 4. WebSocket Support

```cpp
class WebSocketFrame {
public:
    enum OpCode {
        CONTINUATION = 0x0,
        TEXT = 0x1,
        BINARY = 0x2,
        CLOSE = 0x8,
        PING = 0x9,
        PONG = 0xA
    };
    
private:
    bool fin_;
    OpCode opcode_;
    bool masked_;
    uint64_t payload_length_;
    std::vector<uint8_t> payload_;
    
public:
    static std::optional<WebSocketFrame> parse(const std::vector<uint8_t>& data);
    std::vector<uint8_t> serialize() const;
    
    // Getters and setters
    bool fin() const { return fin_; }
    OpCode opcode() const { return opcode_; }
    const std::vector<uint8_t>& payload() const { return payload_; }
};

class WebSocketConnection {
private:
    std::shared_ptr<TcpConnection> tcp_connection_;
    std::string client_id_;
    std::atomic<bool> connected_;
    
public:
    WebSocketConnection(std::shared_ptr<TcpConnection> conn, const std::string& client_id);
    
    void sendText(const std::string& message);
    void sendBinary(const std::vector<uint8_t>& data);
    void sendPing();
    void sendPong();
    void close();
    
    bool isConnected() const { return connected_; }
    const std::string& clientId() const { return client_id_; }
};

class WebSocketManager {
private:
    std::unordered_map<std::string, std::shared_ptr<WebSocketConnection>> connections_;
    std::shared_mutex connections_mutex_;
    
public:
    bool handleUpgrade(const HttpRequest& req, HttpResponse* resp, 
                      std::shared_ptr<TcpConnection> conn);
    void addConnection(std::shared_ptr<WebSocketConnection> conn);
    void removeConnection(const std::string& client_id);
    void broadcast(const std::string& message);
    void sendToClient(const std::string& client_id, const std::string& message);
    size_t getConnectionCount() const;
};
```

## Data Models

### 1. Enhanced HTTP Models

```cpp
// Enhanced HttpRequest with additional security and parsing features
class EnhancedHttpRequest : public HttpRequest {
private:
    std::unordered_map<std::string, std::string> cookies_;
    std::unordered_map<std::string, std::string> form_data_;
    std::vector<FileUpload> uploaded_files_;
    std::string client_ip_;
    std::string user_agent_;
    
public:
    void parseCookies();
    void parseFormData();
    void parseMultipartData();
    
    const std::unordered_map<std::string, std::string>& cookies() const { return cookies_; }
    const std::unordered_map<std::string, std::string>& formData() const { return form_data_; }
    const std::vector<FileUpload>& uploadedFiles() const { return uploaded_files_; }
    
    void setClientIP(const std::string& ip) { client_ip_ = ip; }
    const std::string& clientIP() const { return client_ip_; }
};

// File upload handling
struct FileUpload {
    std::string field_name;
    std::string filename;
    std::string content_type;
    std::vector<uint8_t> data;
    size_t size() const { return data.size(); }
};
```

### 2. Metrics and Monitoring Models

```cpp
struct RequestMetrics {
    std::string path;
    std::string method;
    int status_code;
    std::chrono::milliseconds duration;
    size_t request_size;
    size_t response_size;
    std::chrono::system_clock::time_point timestamp;
};

struct SystemMetrics {
    size_t active_connections;
    size_t total_requests;
    size_t error_count;
    double cpu_usage;
    size_t memory_usage_mb;
    size_t cache_hit_rate;
    std::chrono::system_clock::time_point timestamp;
};

class MetricsCollector {
private:
    std::vector<RequestMetrics> request_metrics_;
    SystemMetrics current_system_metrics_;
    std::mutex metrics_mutex_;
    std::thread collection_thread_;
    
public:
    void recordRequest(const RequestMetrics& metrics);
    void updateSystemMetrics();
    std::string getPrometheusMetrics() const;
    SystemMetrics getCurrentSystemMetrics() const;
};
```

## Error Handling

### Structured Error System

```cpp
enum class ErrorCode {
    SUCCESS = 0,
    INVALID_REQUEST = 1000,
    AUTHENTICATION_FAILED = 1001,
    AUTHORIZATION_FAILED = 1002,
    RATE_LIMITED = 1003,
    VALIDATION_ERROR = 1004,
    INTERNAL_ERROR = 5000,
    DATABASE_ERROR = 5001,
    CACHE_ERROR = 5002,
    NETWORK_ERROR = 5003
};

class ServerError {
private:
    ErrorCode code_;
    std::string message_;
    std::string details_;
    std::chrono::system_clock::time_point timestamp_;
    
public:
    ServerError(ErrorCode code, const std::string& message, const std::string& details = "");
    
    ErrorCode code() const { return code_; }
    const std::string& message() const { return message_; }
    const std::string& details() const { return details_; }
    std::chrono::system_clock::time_point timestamp() const { return timestamp_; }
    
    nlohmann::json toJson() const;
    int toHttpStatusCode() const;
};

class ErrorHandler {
public:
    static void handleError(const ServerError& error, HttpResponse* response);
    static void logError(const ServerError& error);
    static std::string formatErrorResponse(const ServerError& error);
};
```

## Testing Strategy

### 1. Unit Testing Framework

```cpp
// Enhanced testing utilities
class TestServer {
private:
    std::unique_ptr<TcpServer> server_;
    std::thread server_thread_;
    uint16_t port_;
    
public:
    TestServer();
    ~TestServer();
    
    void start();
    void stop();
    uint16_t port() const { return port_; }
    
    // Test utilities
    HttpResponse sendRequest(const HttpRequest& request);
    bool isRunning() const;
};

class MockDatabase : public DatabaseConnection {
private:
    std::unordered_map<std::string, std::string> mock_data_;
    
public:
    void setMockData(const std::string& key, const std::string& value);
    bool execute(const std::string& query) override;
    std::unique_ptr<ResultSet> query(const std::string& sql) override;
    bool isValid() const override { return true; }
    void reset() override {}
};
```

### 2. Integration Testing

```cpp
class IntegrationTestSuite {
public:
    void testMiddlewarePipeline();
    void testAuthenticationFlow();
    void testCachePerformance();
    void testWebSocketCommunication();
    void testFileUploadDownload();
    void testDatabaseOperations();
    void testSecurityFeatures();
    void testMetricsCollection();
};
```

### 3. Performance Testing

```cpp
class PerformanceTestSuite {
public:
    void benchmarkRequestThroughput();
    void benchmarkConcurrentConnections();
    void benchmarkMemoryUsage();
    void benchmarkCachePerformance();
    void benchmarkDatabasePooling();
    
private:
    void generateLoad(int concurrent_clients, int requests_per_client);
    void measureLatency();
    void measureThroughput();
};
```

## Deployment Architecture

### Container Configuration

```dockerfile
# Multi-stage build for optimized production image
FROM ubuntu:22.04 as builder
RUN apt-get update && apt-get install -y \
    build-essential cmake git curl zip unzip tar \
    pkg-config libssl-dev

# Install vcpkg
RUN git clone https://github.com/Microsoft/vcpkg.git /opt/vcpkg
RUN /opt/vcpkg/bootstrap-vcpkg.sh

COPY . /app
WORKDIR /app
RUN cmake -B build -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake \
    -DCMAKE_BUILD_TYPE=Release
RUN cmake --build build --parallel

FROM ubuntu:22.04
RUN apt-get update && apt-get install -y \
    libssl3 ca-certificates && \
    rm -rf /var/lib/apt/lists/*

COPY --from=builder /app/build/my_server_app /usr/local/bin/
COPY --from=builder /app/config/ /etc/server/
COPY --from=builder /app/www/ /var/www/

EXPOSE 8080 8443
HEALTHCHECK --interval=30s --timeout=3s --start-period=5s --retries=3 \
    CMD curl -f http://localhost:8080/health || exit 1

USER nobody
CMD ["/usr/local/bin/my_server_app", "--config", "/etc/server/production.json"]
```

### Monitoring Integration

```yaml
# Prometheus configuration
global:
  scrape_interval: 15s

scrape_configs:
  - job_name: 'cpp-http-server'
    static_configs:
      - targets: ['localhost:8080']
    metrics_path: '/metrics'
    scrape_interval: 5s

  - job_name: 'node-exporter'
    static_configs:
      - targets: ['localhost:9100']
```

This design provides a comprehensive foundation for implementing all the enterprise-level features while maintaining the existing architecture's strengths and ensuring scalability, security, and maintainability.