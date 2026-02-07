# Project: C++ Chat Server - Bug Audit

## Project Overview
使用 OpenSpec 管理 C++ 聊天服务器代码库的安全性和稳定性修复。

## Directory Structure

```
openspec/
├── project.md                 # 本项目文件
├── AGENTS.md                  # Agent 指南
├── changes/                   # 变更提案
│   └── audit-critical-bugs/   # 当前提案
│       ├── proposal.md        # 提案概述
│       ├── tasks.md           # 任务分解
│       ├── design.md          # 架构设计
│       └── specs/             # 详细规范
│           ├── sql-injection-fixes/
│           ├── null-pointer-checks/
│           ├── race-condition-fixes/
│           └── memory-safety-fixes/
└── specs/                     # 全局规范（可选）
```

## Active Change
- **ID**: `audit-critical-bugs`
- **Status**: 提案阶段
- **目标**: 修复 32 个安全漏洞和稳定性问题

## Severity Summary
- Critical: 7 个（崩溃、数据丢失、SQL 注入）
- High: 8 个（安全、死锁、资源泄漏）
- Medium: 8 个（逻辑错误、锁粒度）
- Low: 9 个（代码优化、错误处理）

## Next Steps
1. 审查 proposal.md 和 design.md
2. 批准后开始 Phase 1 实施
3. 每个 Phase 完成后运行回归测试
