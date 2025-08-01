# Phase 7 前端架构文档

## 📁 文件结构

```
www/
├── css/                        # 样式表目录
│   ├── dashboard.css          # 仪表盘样式 (x.ai 主题设计)
│   ├── style.css              # 主页样式
│   └── test-frontend.css      # 测试页面样式
├── js/                         # JavaScript 目录
│   ├── dashboard.js           # 仪表盘核心功能 (WebSocket、数据处理)
│   └── test-frontend.js       # 前端测试功能 (数据模拟)
├── images/                     # 图片资源
│   └── spdlog.png
├── dashboard.html             # 实时监控仪表盘主页面
├── test-frontend.html         # 前端功能测试页面
├── index.html                 # 项目主页
└── compression-test.html      # 压缩功能测试页面
```

## 🏗️ 架构特点

### 1. 关注点分离 (Separation of Concerns)
- **HTML**: 纯语义化结构，专注内容组织
- **CSS**: 完整的视觉表现，支持响应式设计
- **JavaScript**: 业务逻辑与交互功能

### 2. 模块化设计
- **dashboard.js**: 使用 ES6 类设计，包含 `DashboardWebSocket`、`TestDataHandler` 等模块
- **test-frontend.js**: `MockDataGenerator` 和 `TestPageInitializer` 类，功能清晰分离

### 3. 可访问性 (Accessibility)
- 语义化 HTML 标签 (`<header>`, `<section>`, `<main>`)
- ARIA 标签支持 (`aria-label`, `aria-live`, `role`)
- 键盘导航友好
- 屏幕阅读器兼容

### 4. 响应式设计
- 移动设备优先的 CSS 媒体查询
- 弹性布局和网格系统
- 触摸友好的交互元素

## 🎨 设计系统

### 配色方案 (x.ai 风格)
```css
--primary-blue: #00B8FF          /* 主蓝色 */
--success-green: #00ff88         /* 成功绿色 */
--warning-orange: #ffaa00        /* 警告橙色 */
--danger-red: #ff4444            /* 错误红色 */
--background-dark: #00000A       /* 深色背景 */
--glass-surface: rgba(255,255,255,0.08)  /* 玻璃态表面 */
```

### 组件系统
- **按钮**: 渐变背景，悬停效果，状态变体
- **卡片**: 玻璃态毛玻璃效果，边框发光
- **状态指示器**: 颜色编码的实时状态显示
- **数据表格**: 响应式网格布局，交互式排序

## 🔌 WebSocket 集成

### 数据流架构
```
Backend Server ──→ WebSocket ──→ Dashboard.js ──→ DOM Update
                       ↓
                  Test Server ──→ Mock Data ──→ iframe Communication
```

### 消息格式 (Phase 7 JSON 协议)
```javascript
{
    "timestamp": 1234567890,
    "server_info": {
        "name": "my_server",
        "version": "3.0.0",
        "build": "Phase7-RealTimeMonitoring",
        "uptime_seconds": 12345
    },
    "http_metrics": {
        "total_requests": 1000,
        "active_connections": 25,
        "average_response_time_ms": 45.2,
        "requests_per_second": 15.8,
        "status_codes": {
            "2xx_success": 950,
            "4xx_client_error": 30,
            "5xx_server_error": 20
        },
        "endpoints": [
            {
                "path": "GET /api/metrics",
                "request_count": 100,
                "avg_duration_ms": 25.5,
                "last_accessed": 1234567890,
                "status_codes": { "200": 98, "404": 2 }
            }
        ]
    },
    "system_metrics": {
        "memory_usage_mb": 128.5,
        "cpu_usage_percent": 15.2
    },
    "websocket_metrics": {
        "active_connections": 5,
        "messages_sent": 1000,
        "messages_received": 500
    }
}
```

## 🧪 测试功能

### 模拟数据生成器
- **实时模拟**: 每2秒生成一次请求数据
- **状态码测试**: 支持2xx、4xx、5xx错误模拟
- **高负载测试**: 快速生成100个请求
- **数据重置**: 一键恢复初始状态

### 统计监控
- 总请求数计数
- 成功/错误请求分类
- 模拟运行次数统计
- 实时状态显示

## 🚀 部署说明

### 开发环境
```bash
# 启动开发服务器
cd /path/to/my_server
python3 -m http.server 8000 --directory www

# 访问地址
http://localhost:8000/dashboard.html      # 实时监控仪表盘
http://localhost:8000/test-frontend.html  # 前端功能测试
```

### 生产环境考虑
- 使用 Nginx 作为静态文件服务器
- 启用 gzip 压缩
- 配置 CDN 加速静态资源
- 实施 CSP (Content Security Policy)

## 📱 浏览器兼容性

### 支持的浏览器
- Chrome/Edge 88+
- Firefox 85+
- Safari 14+
- 移动浏览器 (iOS Safari, Chrome Mobile)

### 使用的现代 Web 特性
- CSS Grid Layout
- CSS Custom Properties (CSS Variables)
- ES6 Classes and Modules
- WebSocket API
- PostMessage API (iframe 通信)
- CSS backdrop-filter (毛玻璃效果)

## 🔧 开发工具集成

### VS Code 推荐扩展
- HTML CSS Support
- JavaScript (ES6) code snippets
- Live Server
- Prettier - Code formatter

### 代码规范
- 使用 2 空格缩进
- CSS 属性按字母顺序排列
- JavaScript 使用 ES6+ 语法
- 注释采用中英文混合，关键架构决策必须注释

---

**更新时间**: 2024-07-23  
**版本**: Phase 7 - 前端架构重构完成
