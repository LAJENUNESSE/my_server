# 配置热重载功能测试手册

## 🚀 快速测试指南

### 前置条件
```bash
# 1. 确认服务器运行
ps aux | grep my_server_app

# 2. 备份配置文件
cp server.json server.json.backup

# 3. 确认热重载功能启用
curl http://localhost:9999/health
# 查看日志中的: "hot_reload_enabled":true
```

## 📋 标准测试用例

### 1. 线程池测试 ⭐ (推荐)
```bash
# 修改线程数
sed -i 's/"thread_num": 4/"thread_num": 8/' server.json

# 等待3秒
sleep 3

# 验证服务正常
curl http://localhost:9999/health

# 恢复配置
sed -i 's/"thread_num": 8/"thread_num": 4/' server.json
```

### 2. 速率限制测试
```bash
# 修改为严格限制
sed -i 's/"capacity": 20.0/"capacity": 5.0/' server.json
sed -i 's/"rate": 2.0/"rate": 1.0/' server.json

# 快速发送请求测试
for i in {1..8}; do curl -s http://localhost:9999/health; echo " (Request $i)"; done

# 恢复配置  
cp server.json.backup server.json
```

### 3. 数据库连接池测试
```bash
# 修改连接池大小
sed -i 's/"pool_size": 10/"pool_size": 20/' server.json

# 检查配置生效
curl http://localhost:9999/ready | grep -i pool

# 恢复配置
sed -i 's/"pool_size": 20/"pool_size": 10/' server.json
```

### 4. 错误处理测试 ⚠️ 
```bash
# 创建无效配置（会导致服务器崩溃）
echo '{"port": 9999, "invalid": }' > server.json

# 观察服务器状态
ps aux | grep my_server_app

# 恢复并重启
cp server.json.backup server.json
./build/my_server_app &
```

## 🔍 监控要点

### 成功的热重载日志模式:
```
ConfigWatchService started successfully
Configuration file change detected  
Configuration reloaded successfully
Configuration hot reloaded successfully
```

### 失败的日志模式:
```
Failed to reload config file
Config change callback failed
Failed to parse config file
```

### 关键指标检查:
```bash
# 服务器启动时间（uptime应该持续增长）
curl -s http://localhost:9999/health | grep uptime

# 连接数统计
curl -s http://localhost:9999/metrics | grep connections

# 服务状态
curl -s http://localhost:9999/ready | grep overall_status
```

## ⚡ 快速验证脚本

创建自动化测试脚本：

```bash
#!/bin/bash
# hot-reload-test.sh

echo "🧪 开始配置热重载测试..."

# 1. 备份配置
cp server.json server.json.test.backup
echo "✅ 配置文件已备份"

# 2. 测试线程池调整
echo "📊 测试线程池大小调整..."
sed -i 's/"thread_num": 4/"thread_num": 6/' server.json
sleep 2
HEALTH=$(curl -s http://localhost:9999/health)
if [[ $HEALTH == *"ok"* ]]; then
    echo "✅ 线程池测试通过"
else
    echo "❌ 线程池测试失败"
fi

# 3. 测试速率限制
echo "🚦 测试速率限制调整..."
sed -i 's/"capacity": 20.0/"capacity": 10.0/' server.json
sleep 2
READY=$(curl -s http://localhost:9999/ready)
if [[ $READY == *"ready"* ]]; then
    echo "✅ 速率限制测试通过"
else
    echo "❌ 速率限制测试失败"
fi

# 4. 恢复配置
cp server.json.test.backup server.json
echo "🔄 配置已恢复"

echo "✨ 热重载测试完成！"
```

## 🎯 测试检查清单

- [ ] 服务器进程ID在配置变更前后保持不变
- [ ] uptime_seconds 持续递增（无重启）
- [ ] API响应时间无明显增加
- [ ] 日志中出现配置重载成功消息
- [ ] 新配置参数生效（通过API验证）
- [ ] 错误配置不会导致服务崩溃（当前有问题）

## 🚨 已知限制

1. **配置语法错误会导致服务器退出** - 需要修复
2. **端口号变更不会生效** - 需要重启服务器
3. **SSL证书路径变更需要重启** - 安全限制
4. **日志文件路径变更需要重启** - 文件句柄限制

## 📞 故障排除

### 服务器无响应:
```bash
# 检查进程状态
ps aux | grep my_server_app

# 检查端口占用
netstat -tlnp | grep 9999

# 重启服务器
./build/my_server_app &
```

### 配置不生效:
```bash
# 检查配置文件语法
python3 -m json.tool server.json

# 检查文件权限
ls -la server.json

# 手动触发重载（暂不支持）
# kill -HUP $(pgrep my_server_app)
```

---
**快速参考版本:** 1.0  
**适用版本:** Phase 4.3+  
**最后更新:** 2025-07-27
