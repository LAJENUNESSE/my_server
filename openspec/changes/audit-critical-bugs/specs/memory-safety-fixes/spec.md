# Memory Safety and Resource Management Fixes

## ADDED Requirements

#### Requirement: INTEGER_OVERFLOW_PROTECTION
所有整数运算必须防止溢出和下溢，使用饱和运算或提前检查。

**Scenario: 内存池容量计算**
GIVEN `MemoryPool::getAvailableBlocks()` 计算可用块数
WHEN 执行 `maxBlocks_ - usedBlocks` 时
THEN 必须先验证 usedBlocks <= maxBlocks_
AND 如果可能溢出，返回 0 而不是负数

**Scenario: 大数乘法保护**
GIVEN 计算 `allBlocks_.size() * blocksPerChunk`
WHEN 结果可能超过 size_t 范围时
THEN 必须先检查溢出
AND 或改用除法比较避免溢出

#### Requirement: DIVISION_BY_ZERO_PROTECTION
除法运算前必须验证除数非零。

**Scenario: 内存池块大小验证**
GIVEN `MemoryPool` 构造函数接收 blockSize 参数
WHEN blockSize == 0 时
THEN 必须抛出异常或返回错误
AND 禁止执行 `8192 / blockSize_`

**Scenario: 块大小范围检查**
GIVEN 初始化内存池时
WHEN blockSize_ > 8192 时
THEN 必须抛出异常或返回错误
AND 禁止创建无效的内存池配置

#### Requirement: COMPLETE_RESOURCE_CLEANUP
资源释放时必须清理所有相关数据结构和引用。

**Scenario: WebSocket 连接完全注销**
GIVEN `unregisterUserConnection()` 被调用
WHEN 从 userConnections_ 和 connectionToUser_ 中移除时
THEN 也必须从 connectionRooms_ 中移除
AND 确保没有残留引用导致内存泄漏

**Scenario: 智能指针生命周期管理**
GIVEN 使用 shared_ptr 管理连接
WHEN 连接关闭时
THEN 确保所有 shared_ptr 引用都被清除
AND 对象能被正确销毁

#### Requirement: RETURN_VALUE_CHECKING
所有可能失败的函数返回值必须被检查。

**Scenario: WebSocket 发送结果检查**
GIVEN 调用 `connection->sendText()`
WHEN 函数返回 bool 表示成功/失败时
THEN 调用者必须检查返回值
AND 失败时采取适当的错误处理

**Scenario: UUID 生成验证**
GIVEN 调用 `uuid_generate()`
WHEN 函数可能失败时
THEN 必须验证返回值
AND 失败时使用备用方案或报错

## MODIFIED Requirements

#### Requirement: THREAD_POOL_VALIDATION
线程池必须验证配置参数的有效性。

**Scenario: 线程数验证**
GIVEN 创建 ThreadPool 时传入线程数
WHEN threads == 0 时
THEN 必须抛出异常或使用默认值
AND 禁止创建无工作线程的线程池

## REMOVED Requirements

#### Requirement: ASSUME_VALID_INPUT
禁止假设输入参数总是有效的编程假设。

**Scenario: 移除隐式假设**
GIVEN 函数接收用户输入或外部数据
WHEN 没有验证时
THEN 必须添加参数验证
AND 拒绝无效输入而不是假设它们不会发生
