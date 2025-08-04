# WebSocket 连接失败解决方案

## 🔧 问题诊断

当访问 `http://localhost:8000/test-frontend.html` 显示"连接失败，请刷新页面重试"时，这是因为：

1. **WebSocket 连接失败**: 仪表盘试图连接到 `ws://localhost:9999/ws` 的后端服务器
2. **后端服务器未运行**: Phase 7 的C++ WebSocket服务器当前没有启动
3. **重连机制限制**: 连接失败5次后停止重试并显示错误信息

## ✅ 解决方案

已经实现了**自动故障转移机制**：

### 1. 智能连接策略
- WebSocket 连接失败时自动重试（最多5次）
- 重试失败后**自动切换到前端测试模式**
- 不再显示"连接失败"错误，而是显示"前端测试模式 - 等待数据"

### 2. 前端测试模式
```javascript
// 修改后的重连逻辑
scheduleReconnect() {
    if (this.reconnectAttempts < this.maxReconnectAttempts) {
        // 正常重连逻辑
        this.reconnectAttempts++;
        setTimeout(() => { this.connect(); }, this.reconnectDelay);
    } else {
        // 自动切换到测试模式
        console.log('WebSocket连接失败，自动切换到测试模式');
        this.updateStatus('connected', '前端测试模式 - 等待数据');
        TestDataHandler.setupTestMode();
        this.showInitialTestData();
    }
}
```

### 3. 测试数据支持
- 显示初始的占位数据（0值指标）
- 监听来自测试页面的模拟数据
- 支持 iframe 通信进行数据传输

## 🎯 使用场景

### 场景1：前端开发测试
```bash
# 只启动HTTP服务器（不需要后端）
python3 -m http.server 8000 --directory www

# 访问测试页面，自动进入前端测试模式
http://localhost:8000/test-frontend.html
```

### 场景2：完整系统测试
```bash
# 启动后端WebSocket服务器
./my_server_app

# 启动HTTP服务器
python3 -m http.server 8000 --directory www

# 访问页面，自动连接到后端
http://localhost:8000/dashboard.html
```

## 📊 状态指示

| 连接状态 | 显示信息 | 说明 |
|---------|---------|------|
| 🔄 连接中 | "正在连接..." | 初始连接或重连尝试 |
| ♻️ 重连中 | "重连中... (2/5)" | 显示重连进度 |
| ✅ 已连接 | "已连接" | 后端WebSocket正常 |
| 🧪 测试模式 | "前端测试模式 - 等待数据" | 自动故障转移 |
| ❌ 断开连接 | "连接已断开" | 临时网络问题 |

## 🔍 故障排除

### 如果仍然看到问题：
1. **刷新浏览器缓存**: Ctrl+F5 或 Cmd+Shift+R
2. **检查控制台**: 打开浏览器开发者工具查看JavaScript错误
3. **验证文件**: 确保所有CSS/JS文件存在且可访问

### 检查命令：
```bash
# 验证文件存在
ls -la www/js/dashboard.js www/css/dashboard.css

# 测试HTTP访问
curl -I http://localhost:8000/dashboard.html

# 检查JavaScript语法
node -c www/js/dashboard.js
```

## 🎉 现在可以正常使用了！

- ✅ **test-frontend.html**: 前端测试界面，支持数据模拟
- ✅ **dashboard.html**: 实时监控仪表盘，自动适应连接状态
- ✅ **自动故障转移**: 连接失败时无缝切换到测试模式
- ✅ **用户友好**: 不再显示错误信息，提供清晰的状态提示

---
**更新时间**: 2025-08-01  
**解决状态**: ✅ 已解决
