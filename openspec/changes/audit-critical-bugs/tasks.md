# Tasks: Critical Bug Audit and Fix

## Phase 1: Critical Bug Fixes (优先级: P0)

### 1.1 SQL 参数绑定修复 ✅
**文件**: `src/base/ChatMessageService.cpp:460`
**问题**: SQL 参数定义但未绑定
**任务**:
- [x] 修改 `saveMessageToDatabase()` 方法，正确绑定 SQL 参数
- [x] 使用参数化查询传递 message 数据
- [x] 添加错误处理
**验证**: 单元测试验证消息能正确保存到数据库
**实际修改**:
- 添加 `DatabaseService::executeUpdate(sql, params)` 支持参数化查询
- 添加 `DatabaseConnection::execParams` 使用 pqxx::exec_params
- 修复 `ChatMessageService::saveMessageToDatabase` 正确绑定 8 个参数
- 添加 databaseService_ 空指针检查
**提交**: c3e02e4

### 1.2 空指针检查 - ChatMessageService ✅
**文件**: `src/base/ChatMessageService.cpp:83,269`
**问题**: `webSocketHandler_->isUserOnline()` 调用前无空指针检查
**任务**:
- [x] 在调用 `isUserOnline` 前添加空指针检查 (line 83)
- [x] 在调用 `sendMessageToUser` 前添加空指针检查 (line 84)
- [x] 在 `getUnreadMessageCount` 中添加 databaseService_ 空指针检查
- [x] 在 `getServiceStats` 中添加 databaseService_ 和 webSocketHandler_ 空指针检查
- [x] 在 `getUserConversations` 中添加 webSocketHandler_ 空指针检查 (line 269)
**验证**: 构造 nullptr 场景，验证不崩溃
**提交**: 1ba72d0

### 1.3 构造函数依赖检查 ✅
**文件**: `src/base/GroupChatService.cpp:66`
**问题**: 依赖在初始化前被使用
**任务**:
- [x] 重构构造函数，在初始化前验证所有依赖非空
- [x] 如果依赖为空，抛出 std::invalid_argument 异常
**验证**: 单元测试验证空依赖正确处理
**实际修改**:
- 在构造函数中立即验证 databaseService_, chatMessageService_, webSocketHandler_ 非空
- 使用 std::move 优化 shared_ptr 传递
- 快速失败模式：构造时即验证，而非推迟到 initialize()
**提交**: 97c5d24

### 1.4-1.5 竞态条件和 Use-After-Free 修复 ✅
**文件**: `src/base/ChatWebSocketHandler.cpp:391-405, 691-725`
**问题**: TOCTOU 竞态条件 + Use-After-Free 风险
**任务**:
- [x] 重构 `onMessageReceived()`，缩小临界区范围
- [x] 在锁内复制数据，锁外调用处理函数
- [x] 修复 ACK 发送中的 Use-After-Free：复制 shared_ptr 后发送
- [x] 修复 `unregisterUserConnection` 中 `connectionRooms_` 泄漏
**验证**: 并发测试验证无数据竞争和崩溃
**实际修改**:
- 竞态条件修复：line 391-404，复制 senderId 后释放锁，再在锁外调用 handleChatMessage
- Use-After-Free 修复：line 691-725，复制 WebSocketConnection shared_ptr 后在锁外发送 ACK
- 资源泄漏修复：line 145-160，添加 connectionRooms_.erase(kv.first) 清理
**提交**: f0f3d84

### 1.5 Use-After-Free 修复
**文件**: `src/base/ChatWebSocketHandler.cpp:695-715`
**问题**: 发送 ACK 时可能访问已释放内存
**任务**:
- [ ] 在发送 ACK 前验证连接仍在 map 中
- [ ] 使用弱引用或智能指针管理连接生命周期
**验证**: 压力测试验证无崩溃
**预估**: 2.5 小时

### 1.6 内存池整数溢出修复 ✅
**文件**: `src/base/MemoryPool.cpp:34, 87-88`
**问题**: 整数下溢风险 + 除零风险
**任务**:
- [x] 添加除零检查：验证 blockSize > 0
- [x] 添加溢出检查，使用饱和运算
- [x] 确保 `maxBlocks_` 和 `allBlocks_.size()` 运算安全
- [x] 修复 PooledObject 空指针解引用
**验证**: 边界测试验证无溢出
**实际修改**:
- 构造函数：验证 blockSize > 0 且 <= 8192，否则抛出异常
- allocate 方法：使用安全计算 `usedBlocks >= maxBlocks_ ? 0 : maxBlocks_ - usedBlocks`
- PooledObject: 在 operator* 和 operator-> 中添加空指针检查并抛出异常
**提交**: 663339d
- 同时修复 High Bug #11 (除零) 和 #12 (PooledObject)

## Phase 2: High Severity Bug Fixes (优先级: P1)

### 2.1 SQL 注入漏洞修复
**文件**: `src/base/GroupChatService.cpp` 多处
**问题**: 多处使用字符串拼接构造 SQL
**任务**:
- [ ] 将所有 SQL 构造改为参数化查询
- [ ] 涉及位置: 127-130, 144-147, 278-279, 354, 561, 778, 856
**验证**: 安全扫描工具验证无 SQL 注入
**预估**: 4 小时

### 2.2 ChatMessageService SQL 参数绑定
**文件**: `src/base/ChatMessageService.cpp:129,294-296`
**问题**: executeQuery/executeUpdate 使用占位符但未传参
**任务**:
- [ ] 修复所有 SQL 查询的参数绑定
**验证**: 单元测试验证查询正确执行
**预估**: 2 小时

### 2.3 死锁风险修复
**文件**: `src/base/ChatWebSocketHandler.cpp:250-266`
**问题**: `broadcastMessage()` 可能重复获取锁
**任务**:
- [ ] 重构锁获取逻辑，避免嵌套锁
- [ ] 或使用递归锁
**验证**: 死锁检测工具验证
**预估**: 2 小时

### 2.4 资源泄漏修复
**文件**: `src/base/ChatWebSocketHandler.cpp:145-160`
**问题**: `connectionRooms_` 未清理
**任务**:
- [ ] 在 `unregisterUserConnection()` 中添加 `connectionRooms_` 清理逻辑
**验证**: 内存泄漏检测工具验证
**预估**: 1 小时

### 2.5 内存池除零检查
**文件**: `src/base/MemoryPool.cpp:87-88`
**问题**: 无 `blockSize_` 验证
**任务**:
- [ ] 添加 `blockSize_ > 0` 验证
- [ ] 添加 `blockSize_ <= 8192` 验证
**验证**: 边界测试
**预估**: 1 小时

### 2.6 PooledObject 空指针检查
**文件**: `src/base/MemoryPool.h:121-157`
**问题**: `operator*` 和 `operator->` 无空指针检查
**任务**:
- [ ] 在解引用前添加空指针断言或检查
**验证**: 单元测试
**预估**: 1 小时

## Phase 3: Medium & Low Severity Fixes (优先级: P2)

### 3.1 死代码清理
**文件**: `src/base/ChatMessageService.cpp:133-137`
**问题**: if-else 分支执行相同代码
**任务**:
- [ ] 删除重复代码或修正逻辑
**预估**: 0.5 小时

### 3.2 锁粒度优化
**文件**: `src/base/ChatWebSocketHandler.cpp:629-664`
**问题**: 锁内调用外部处理器
**任务**:
- [ ] 缩小临界区，在调用外部处理器前释放锁
**预估**: 2 小时

### 3.3 线程池空线程检查
**文件**: `src/base/thread_pool/ThreadPool.cpp:4`
**问题**: 允许 threads=0
**任务**:
- [ ] 添加 threads > 0 验证
**预估**: 0.5 小时

### 3.4 其他低优先级修复
**任务**:
- [ ] 修复 `sendOnlineUsersSnapshot()` 空指针检查 (line 782)
- [ ] 修复 `sendText()` 返回值检查 (line 336)
- [ ] 优化 map 重复查找 (lines 449-497)
- [ ] 修复缺失的 bounds check (line 972, 977, 982, 1010)
**预估**: 3 小时

## 验证任务

### 单元测试
- [ ] 为每个修复添加回归测试
- [ ] 添加边界条件测试
- [ ] 添加并发安全测试

### 集成测试
- [ ] 全链路消息测试
- [ ] 高并发压力测试
- [ ] 内存泄漏测试

### 代码审查
- [ ] 自我审查
- [ ] 团队审查

## 时间估算
- Phase 1 (Critical): 11.5 小时
- Phase 2 (High): 11 小时
- Phase 3 (Med/Low): 6 小时
- 测试与验证: 8 小时
- **总计**: ~36.5 小时
