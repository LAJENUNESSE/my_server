# Null Pointer and Defensive Programming Fixes

## ADDED Requirements

#### Requirement: NULL_POINTER_CHECKS
所有指针/引用使用前必须验证非空，特别是依赖注入的服务指针。

**Scenario: WebSocketHandler 空检查**
GIVEN `ChatMessageService` 已初始化
WHEN 调用 `webSocketHandler_->isUserOnline()` 前
THEN 必须验证 `webSocketHandler_ != nullptr`
AND 如果为 null，返回 INTERNAL_ERROR 并记录日志

**Scenario: DatabaseService 空检查**
GIVEN `ChatMessageService` 执行数据库操作
WHEN 调用 `databaseService_->executeQuery()` 前
THEN 必须验证 `databaseService_ != nullptr`
AND 如果为 null，返回 DATABASE_ERROR 并记录日志

**Scenario: 构造函数依赖验证**
GIVEN `GroupChatService` 被构造
WHEN 接收 databaseService 和 webSocketHandler 参数时
THEN 必须在构造函数体中验证所有依赖非空
AND 如果任何依赖为 null，抛出 std::invalid_argument

#### Requirement: POOLED_OBJECT_SAFETY
`PooledObject` 类必须在解引用前验证指针有效性。

**Scenario: 空分配处理**
GIVEN 内存池分配失败返回 nullptr
WHEN `PooledObject` 包装空指针时
THEN `operator*` 和 `operator->` 必须检查 ptr_ 非空
AND 如果 ptr_ 为 null，抛出异常或返回安全默认值

#### Requirement: SAFE_NULL_HANDLING
函数必须验证参数有效性，拒绝 null 指针参数。

**Scenario: sendOnlineUsersSnapshot 参数验证**
GIVEN 调用 `sendOnlineUsersSnapshot(connection)`
WHEN connection 参数为 nullptr 时
THEN 函数应立即返回，不执行任何操作
AND 记录警告日志

## MODIFIED Requirements

#### Requirement: SERVICE_INITIALIZATION_ORDER
服务初始化必须确保依赖在首次使用前已验证。

**Scenario: 延迟初始化安全**
GIVEN 服务采用延迟初始化模式
WHEN 首次使用依赖时
THEN 在使用前必须检查依赖是否已初始化
AND 如果未初始化，尝试初始化或返回错误

## REMOVED Requirements

#### Requirement: ASSUME_VALID_POINTERS
禁止假设指针永远非空的编程假设。

**Scenario: 移除隐式假设**
GIVEN 代码中直接解引用指针
WHEN 没有前置空检查
THEN 必须添加空检查或断言
AND 移除"不会发生"的侥幸心理
