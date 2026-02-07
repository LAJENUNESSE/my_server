# Race Condition and Thread Safety Fixes

## ADDED Requirements

#### Requirement: ATOMIC_CHECK_AND_USE
检查和使用共享数据必须在同一临界区内完成，禁止 TOCTOU 竞态条件。

**Scenario: WebSocket 连接状态检查**
GIVEN `ChatWebSocketHandler::onMessageReceived()` 处理消息
WHEN 检查用户连接状态并发送消息时
THEN 检查和使用必须在同一锁保护下进行
AND 禁止先解锁再使用的模式

**Scenario: 连接有效性验证**
GIVEN 需要验证 WebSocket 连接是否有效
WHEN 在临界区内获取连接引用时
THEN 使用智能指针增加引用计数
AND 确保锁释放后连接仍然有效

#### Requirement: LOCK_HIERARCHY
多锁场景必须定义全局锁获取顺序，禁止循环依赖导致的死锁。

**Scenario: broadcastMessage 死锁预防**
GIVEN `broadcastMessage()` 调用 `sendMessageToUser()`
WHEN 两个方法都需要获取 connectionsMutex_ 时
THEN 必须确保锁只被获取一次（使用递归锁或重构）
AND 禁止嵌套获取同一个互斥锁

**Scenario: 锁粒度最小化**
GIVEN `handleChatMessage()` 需要访问共享数据并调用外部处理器
WHEN 设计临界区时
THEN 只保护对共享数据的访问
AND 在调用外部处理器前必须释放锁

#### Requirement: SAFE_ITERATION_UNDER_LOCK
在锁保护的容器上迭代时，禁止在迭代过程中解锁或修改容器结构。

**Scenario: 连接清理安全迭代**
GIVEN `onConnectionClose()` 清理多个 map
WHEN 遍历容器时
THEN 可以安全地删除当前迭代器
AND 禁止在遍历时解锁 mutex

## MODIFIED Requirements

#### Requirement: CONCURRENT_MAP_ACCESS
多线程访问的 map 必须使用适当的同步机制。

**Scenario: 用户连接 map 保护**
GIVEN `userConnections_` 被多个线程访问
WHEN 读取或修改时
THEN 必须持有 connectionsMutex_
AND 禁止无锁访问

## REMOVED Requirements

#### Requirement: ASSUME_SINGLE_THREADED
禁止假设代码只在单线程环境中运行的设计。

**Scenario: 移除无锁假设**
GIVEN 代码直接访问共享数据
WHEN 没有同步保护时
THEN 必须添加适当的锁或使用原子操作
AND 移除"这个函数不会被并发调用"的假设
