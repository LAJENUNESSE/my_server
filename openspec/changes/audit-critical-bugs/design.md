# Design: Critical Bug Fix Architecture

## 问题分析

### 根本原因分类

1. **API 误用 (35%)**
   - SQL 参数绑定遗漏
   - 返回值未检查
   - 边界条件未验证

2. **并发安全 (25%)**
   - 锁粒度不当
   - 竞态条件
   - 死锁风险

3. **空值处理 (20%)**
   - 缺少 nullptr 检查
   - 依赖注入验证缺失

4. **资源管理 (15%)**
   - 内存泄漏
   - 资源清理不完整

5. **数值安全 (5%)**
   - 整数溢出
   - 除零风险

## 设计决策

### 1. SQL 参数绑定模式

**问题**: 多处 SQL 查询定义了 `$N` 占位符但未绑定实际参数。

**解决方案**:
```cpp
// 错误示例 - 当前代码
std::string sql = "INSERT INTO table VALUES ($1, $2)";
databaseService_->executeUpdate(sql);  // 参数未绑定！

// 正确模式 - 目标代码  
std::string sql = "INSERT INTO table VALUES ($1, $2)";
std::vector<DbParam> params = {
    {message.id, DbType::STRING},
    {message.content, DbType::STRING}
};
databaseService_->executeUpdate(sql, params);
```

**设计原则**:
- 强制参数化查询，禁止字符串拼接
- 使用类型安全的参数包装

### 2. 防御性编程模式

**空指针检查策略**:
```cpp
// 使用断言 + 运行时检查
void ChatMessageService::sendMessage(const Message& msg) {
    // 断言用于开发阶段快速失败
    assert(webSocketHandler_ != nullptr && "webSocketHandler_ must be initialized");
    
    // 运行时检查用于生产环境优雅降级
    if (!webSocketHandler_) {
        LOG_ERROR("webSocketHandler_ is null");
        return MessageSendResult::INTERNAL_ERROR;
    }
    
    // 安全使用
    if (webSocketHandler_->isUserOnline(msg.receiverId)) {
        // ...
    }
}
```

**依赖验证策略**:
```cpp
// 构造函数验证模式
GroupChatService::GroupChatService(
    std::shared_ptr<DatabaseService> db,
    std::shared_ptr<WebSocketHandler> ws
) : databaseService_(std::move(db)),
    webSocketHandler_(std::move(ws)) {
    
    // 尽早验证，快速失败
    if (!databaseService_) {
        throw std::invalid_argument("databaseService_ cannot be null");
    }
    if (!webSocketHandler_) {
        throw std::invalid_argument("webSocketHandler_ cannot be null");
    }
}
```

### 3. 并发安全模式

**锁粒度优化**:
```cpp
// 问题代码 - 锁内调用外部代码
void ChatWebSocketHandler::handleChatMessage(...) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    // 危险：在锁内调用外部处理器
    messageHandler_->onMessageReceived(userId, message);  // 可能死锁！
}

// 优化模式 - 缩小临界区
void ChatWebSocketHandler::handleChatMessage(...) {
    std::string userId;
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);
        auto it = connectionToUser_.find(connection);
        if (it == connectionToUser_.end()) return;
        userId = it->second;  // 复制数据
    }  // 锁在这里释放
    
    // 安全调用外部处理器
    messageHandler_->onMessageReceived(userId, message);
}
```

**竞态条件防护**:
```cpp
// TOCTOU 修复 - 验证和使用必须在同一临界区
void ChatWebSocketHandler::onMessageReceived(...) {
    std::shared_ptr<WebSocketConnection> conn;
    {
        std::lock_guard<std::mutex> lock(connectionsMutex_);
        auto it = userConnections_.find(userId);
        if (it == userConnections_.end() || !it->second) {
            return;  // 用户不在线
        }
        conn = it->second;  // 增加引用计数
    }  // 锁释放，但 conn 保持有效
    
    // 安全使用 conn，即使连接已断开
    if (conn && conn->isConnected()) {
        conn->send(...);
    }
}
```

### 4. 数值安全检查

**整数运算安全**:
```cpp
// 使用饱和运算防止溢出
size_t MemoryPool::getAvailableBlocks() const {
    size_t used = allBlocks_.size() * (8192 / blockSize_);
    
    // 安全减法
    if (used >= maxBlocks_) {
        return 0;
    }
    return maxBlocks_ - used;
}

// 除零保护
MemoryPool::MemoryPool(size_t blockSize) : blockSize_(blockSize) {
    if (blockSize_ == 0) {
        throw std::invalid_argument("blockSize must be > 0");
    }
    if (blockSize_ > 8192) {
        throw std::invalid_argument("blockSize must be <= 8192");
    }
    // ...
}
```

### 5. 资源管理模式

**RAII 自动清理**:
```cpp
void ChatWebSocketHandler::unregisterUserConnection(...) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    
    // 从所有 map 中移除
    userConnections_.erase(userId);
    connectionToUser_.erase(connection);
    connectionRooms_.erase(connection);  // 之前遗漏！
    
    // connection 会被 shared_ptr 自动释放
}
```

## 风险评估

| 风险 | 概率 | 影响 | 缓解措施 |
|------|------|------|----------|
| 修复引入回归 bug | 中 | 高 | 全面单元测试覆盖 |
| SQL 修改影响性能 | 低 | 中 | 参数化查询通常更快 |
| 锁粒度调整引入新竞态 | 中 | 高 | 严格并发测试 |
| API 变更破坏兼容性 | 低 | 中 | 保持 API 签名不变 |

## 测试策略

1. **单元测试**: 每个修复配一个测试用例
2. **边界测试**: 0、1、最大值等边界
3. **并发测试**: ThreadSanitizer + 压力测试
4. **安全测试**: SQLMap 扫描 SQL 注入
5. **内存测试**: Valgrind/AddressSanitizer

## 实施顺序

1. Critical 级别先修（安全、崩溃问题）
2. High 级别次之（注入、死锁）
3. Medium/Low 级别最后（优化、清理）
4. 每个阶段完成后回归测试
