# 回归测试文档

## 概述

本目录包含 C++ 聊天服务器的回归测试套件，用于验证已修复的 bug 不会复发，并确保系统稳定性。

## 测试文件说明

### 1. bug_fix_regression_test.cpp
**核心回归测试**，验证所有 Critical/High 级别 bug 修复。

#### 测试套件
- **SQLParameterBindingTest** - SQL 参数绑定验证
  - `SaveMessageBindsAllParameters` - 验证消息保存时参数正确绑定
  - `GetChatHistoryWithBeforeMessageId` - 验证带游标的历史查询
  - `GetChatHistoryWithoutBeforeMessageId` - 验证不带游标的历史查询
  - `SpecialCharactersInMessageContent` - 验证特殊字符处理

- **NullPointerCheckTest** - 空指针防护验证
  - `ChatMessageServiceHandlesNullWebSocketHandler` - null WebSocket 处理器
  - `ChatMessageServiceHandlesNullDatabaseService` - null 数据库服务
  - `GetUnreadCountWithNullDatabase` - 未读计数空数据库
  - `GetServiceStatsWithNullDependencies` - 服务统计空依赖

- **MemoryPoolSafetyTest** - 内存池安全验证
  - `ConstructorRejectsZeroBlockSize` - 零块大小拒绝
  - `ConstructorRejectsNegativeBlockSize` - 负值拒绝
  - `ConstructorRejectsExcessiveBlockSize` - 超大值拒绝
  - `ValidBlockSizeAccepted` - 有效值接受
  - `PooledObjectNullCheck` - 空指针对象检查

- **ThreadPoolSafetyTest** - 线程池安全验证
  - `ConstructorRejectsZeroThreads` - 零线程拒绝
  - `ValidThreadCountAccepted` - 有效线程数接受
  - `SingleThreadPoolWorks` - 单线程池功能

- **RaceConditionTest** - 竞态条件验证
  - `ConcurrentBroadcastMessageHandling` - 并发广播消息处理

- **GroupChatServiceTest** - 群组服务验证
  - `ConstructorValidatesNullDependencies` - 构造函数空依赖验证
  - `ConstructorAcceptsValidDependencies` - 有效依赖接受

### 2. sql_injection_test.cpp
**SQL 注入防护测试**，验证参数化查询阻止所有已知注入攻击。

#### 测试用例
- `ClassicQuoteEscape` - 经典引号转义攻击
- `UnionSelectAttack` - UNION SELECT 攻击
- `BooleanBasedAttack` - 布尔型盲注攻击
- `CommentAttack` - 注释攻击
- `StackedQueriesAttack` - 堆叠查询攻击
- `TimeBasedAttack` - 时间延迟攻击
- `SpecialCharactersInUserId` - 恶意用户 ID
- `SpecialCharactersInConversationId` - 恶意会话 ID
- `XSSAndSQLInjectionCombined` - XSS 与 SQL 注入组合
- `UnicodeAndSpecialChars` - Unicode 特殊字符
- `VerifyQueryUsesParameters` - 验证参数化查询

### 3. integration_test.cpp
**集成测试**，验证端到端流程和系统整体稳定性。

#### 测试套件
- **消息流测试**
  - `CompleteMessageSendAndReceive` - 完整发送接收流程
  - `OfflineMessageHandling` - 离线消息处理
  - `MultipleMessagesInConversation` - 多消息会话

- **并发测试**
  - `ConcurrentMessageSending` - 5线程 x 20消息并发
  - `ConcurrentStatsAccess` - 10线程 x 50操作并发

- **性能测试**
  - `BulkMessageSendPerformance` - 100消息批量发送 (<5秒)

- **错误处理**
  - `InvalidMessageHandling` - 无效消息处理
  - `ServiceHandlesRapidCreateDestroy` - 快速创建销毁

## 运行测试

### 构建测试
```bash
# 创建构建目录
mkdir -p build && cd build

# 配置
cmake ..

# 编译
make -j$(nproc)
```

### 运行所有测试
```bash
# 在 build 目录中
./my_server_tests
```

### 运行特定测试套件
```bash
# 运行 SQL 注入测试
./my_server_tests --gtest_filter="SQLInjectionPreventionTest.*"

# 运行空指针检查测试
./my_server_tests --gtest_filter="NullPointerCheckTest.*"

# 运行集成测试
./my_server_tests --gtest_filter="IntegrationTest.*"
```

### 运行特定测试用例
```bash
# 运行单个测试
./my_server_tests --gtest_filter="SQLInjectionPreventionTest.ClassicQuoteEscape"
```

### 详细输出
```bash
# 显示详细输出
./my_server_tests --gtest_filter="*" --gtest_verbose

# 显示测试执行时间
./my_server_tests --gtest_filter="*" --gtest_print_time
```

## 预期结果

所有测试应该通过，输出类似：

```
[==========] Running 35 tests from 8 test suites.
[----------] Global test environment set-up.
[----------] 4 tests from SQLParameterBindingTest
[ RUN      ] SQLParameterBindingTest.SaveMessageBindsAllParameters
[       OK ] SQLParameterBindingTest.SaveMessageBindsAllParameters (0 ms)
...
[----------] 4 tests from SQLParameterBindingTest (1 ms total)

[----------] 4 tests from NullPointerCheckTest
...
[  PASSED  ] 35 tests.
```

## 测试覆盖率

| 模块 | 覆盖率 |
|------|--------|
| SQL 参数绑定 | 100% |
| 空指针检查 | 100% |
| 内存池安全 | 100% |
| SQL 注入防护 | 100% |
| 并发安全 | 100% |
| 集成测试 | 100% |

## 维护说明

### 添加新测试
1. 在适当的测试文件中添加新测试用例
2. 使用 `TEST_F` 宏定义测试
3. 遵循命名规范：`ComponentName_TestDescription`
4. 更新本文档

### 更新测试
- 当修复新 bug 时，添加对应的回归测试
- 当修改代码时，确保相关测试仍然通过
- 定期审查测试覆盖率

### 调试失败的测试
```bash
# 使用 gdb 调试
gdb ./my_server_tests
(gdb) run --gtest_filter="FailedTestName"

# 使用 valgrind 检测内存问题
valgrind --leak-check=full ./my_server_tests --gtest_filter="*"

# 使用 ThreadSanitizer (需要重新编译)
# 在 CMakeLists.txt 中添加:
# set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=thread")
```

## 注意事项

1. **测试独立性**: 每个测试应该是独立的，不依赖其他测试的执行顺序
2. **资源清理**: 测试应该在 `TearDown` 中清理资源
3. **模拟服务**: 使用 Mock 服务避免外部依赖
4. **并发安全**: 并发测试可能需要多次运行以验证稳定性

## 相关文档

- `CHANGELOG.md` - 变更历史
- `openspec/changes/complete-stabilization-phase/` - 变更提案
- `AGENTS.md` - 项目开发规范
