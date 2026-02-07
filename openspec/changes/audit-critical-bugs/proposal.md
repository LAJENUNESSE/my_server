# Proposal: Critical Bug Audit and Fix

## Overview
对 C++ 聊天服务器代码库进行全面的安全审计，修复发现的 32 个关键、高、中、低级别 bug。

## Motivation
代码审计发现多处严重安全漏洞和稳定性问题：
- SQL 参数未绑定导致数据持久化失败
- SQL 注入漏洞可导致数据泄露
- 空指针解引用导致崩溃
- 竞态条件导致数据损坏
- 内存安全问题（整数溢出、除零）

这些 bug 影响系统可靠性、安全性和数据完整性，必须立即修复。

## Scope
本次变更覆盖以下关键模块：
- `src/base/ChatMessageService.cpp` - 消息服务
- `src/base/GroupChatService.cpp` - 群组服务
- `src/base/ChatWebSocketHandler.cpp` - WebSocket 处理器
- `src/base/MemoryPool.cpp` - 内存池
- `src/base/thread_pool/ThreadPool.cpp` - 线程池

## Success Criteria
- [ ] 所有 Critical 级别 bug 修复
- [ ] 所有 High 级别 bug 修复
- [ ] 添加单元测试验证修复
- [ ] 代码审查通过
- [ ] 回归测试通过

## Related Issues
- 无（新发现的 bug）

## Proposal Date
2026-02-07

## Author
代码审计系统
