/**
 * Phase 7 实时监控仪表盘 JavaScript
 * 处理WebSocket连接、数据更新和用户交互
 */

class DashboardWebSocket {
    constructor() {
        this.ws = null;
        this.reconnectAttempts = 0;
        this.maxReconnectAttempts = 3; // 减少到3次
        this.reconnectDelay = 1000; // 减少到1秒
        this.connectionTimeout = 5000; // 5秒连接超时

        // DOM元素引用
        this.statusIndicator = document.getElementById('statusIndicator');
        this.connectionStatus = document.getElementById('connectionStatus');
        this.rawDataElement = document.getElementById('rawData');
        this.lastUpdateElement = document.getElementById('lastUpdate');

        // 初始化连接
        this.connect();
    }

    /**
     * 建立WebSocket连接
     */
    connect() {
        const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
        // 默认WebSocket端口为9999，可通过window.WS_PORT覆盖
        const wsPort = window.WS_PORT || '9999';
        const wsUrl = `${protocol}//${window.location.hostname}:${wsPort}/ws`;

        console.log('连接到WebSocket:', wsUrl);
        this.updateStatus('connecting', '正在连接...');

        try {
            this.ws = new WebSocket(wsUrl);

            // 设置连接超时
            const connectionTimer = setTimeout(() => {
                if (this.ws.readyState === WebSocket.CONNECTING) {
                    console.log('WebSocket连接超时');
                    this.ws.close();
                    this.updateStatus('disconnected', '连接超时');
                    this.scheduleReconnect();
                }
            }, this.connectionTimeout);

            this.ws.onopen = () => {
                clearTimeout(connectionTimer);
                console.log('WebSocket已连接');
                this.updateStatus('connected', '已连接');
                this.reconnectAttempts = 0;
            };

            this.setupEventHandlers();
        } catch (error) {
            console.error('WebSocket连接失败:', error);
            this.updateStatus('disconnected', '连接失败');
            this.scheduleReconnect();
        }
    }

    /**
     * 设置WebSocket事件处理器
     */
    setupEventHandlers() {
        // onopen 已在 connect() 方法中设置

        this.ws.onmessage = (event) => {
            try {
                const data = JSON.parse(event.data);
                this.updateMetrics(data);
                this.updateRawData(data);
                this.updateTimestamp();
            } catch (error) {
                console.error('解析消息失败:', error, event.data);
            }
        };

        this.ws.onclose = (event) => {
            console.log('WebSocket已关闭:', event.code, event.reason);
            this.updateStatus('disconnected', '连接已断开');
            this.scheduleReconnect();
        };

        this.ws.onerror = (error) => {
            console.error('WebSocket错误:', error);
            this.updateStatus('disconnected', '连接错误');
        };
    }

    /**
     * 更新连接状态
     */
    updateStatus(status, message) {
        this.statusIndicator.className = `status-indicator ${status}`;
        this.connectionStatus.textContent = message;
    }

    /**
     * 更新仪表盘指标
     */
    updateMetrics(data) {
        // 根据Phase 7 JSON格式更新指标
        if (data.http_metrics) {
            this.updateElement('httpRequestsTotal', data.http_metrics.total_requests || 0);
            this.updateElement('activeConnections', data.http_metrics.active_connections || 0);
            this.updateElement('avgResponseTime',
                Math.round((data.http_metrics.average_response_time_ms || 0) * 100) / 100);
            this.updateElement('qps',
                Math.round((data.http_metrics.requests_per_second || 0) * 100) / 100);
        }

        // 计算总请求数和总处理时间（从端点统计中汇总）
        if (data.http_metrics && data.http_metrics.endpoints) {
            let totalRequests = 0;
            let totalDuration = 0;

            data.http_metrics.endpoints.forEach(endpoint => {
                totalRequests += endpoint.request_count || 0;
                totalDuration += endpoint.total_duration_ms || 0;
            });

            this.updateElement('totalRequests', totalRequests);
            this.updateElement('totalDuration', Math.round(totalDuration * 100) / 100);
        }

        // 更新服务器运行时间和状态
        if (data.server_info) {
            this.updateServerInfo(data.server_info);
        }

        // 更新系统指标
        if (data.system_metrics) {
            this.updateSystemMetrics(data.system_metrics);
        }

        // 更新状态码统计
        if (data.http_metrics && data.http_metrics.status_codes) {
            this.updateStatusCodes(data.http_metrics.status_codes);
        }

        // 更新端点统计表格
        if (data.http_metrics && data.http_metrics.endpoints) {
            this.updateEndpointsTable(data.http_metrics.endpoints);
        }
    }

    /**
     * 更新服务器信息
     */
    updateServerInfo(serverInfo) {
        if (serverInfo.uptime_seconds !== undefined) {
            this.updateElement('uptime', this.formatUptime(serverInfo.uptime_seconds));
        }
    }

    /**
     * 更新系统指标
     */
    updateSystemMetrics(systemMetrics) {
        if (systemMetrics.memory_usage_mb !== undefined) {
            this.updateElement('memoryUsage', Math.round(systemMetrics.memory_usage_mb * 100) / 100);
        }
        if (systemMetrics.cpu_usage_percent !== undefined) {
            this.updateElement('cpuUsage', Math.round(systemMetrics.cpu_usage_percent * 100) / 100);
        }
    }

    /**
     * 更新状态码统计
     */
    updateStatusCodes(statusCodes) {
        this.updateElement('successRequests', statusCodes['2xx_success'] || 0);
        this.updateElement('clientErrors', statusCodes['4xx_client_error'] || 0);
        this.updateElement('serverErrors', statusCodes['5xx_server_error'] || 0);
    }

    /**
     * 更新端点统计表格
     */
    updateEndpointsTable(endpoints) {
        const tbody = document.getElementById('endpointsBody');
        if (!tbody) return;

        // 清空现有内容
        tbody.innerHTML = '';

        if (endpoints.length === 0) {
            tbody.innerHTML = '<div class="loading-row">暂无端点数据</div>';
            return;
        }

        // 按请求数排序
        const sortedEndpoints = endpoints.sort((a, b) => (b.request_count || 0) - (a.request_count || 0));

        sortedEndpoints.forEach(endpoint => {
            const row = document.createElement('div');
            row.className = 'table-row';

            const lastAccessed = this.formatTimeAgo(endpoint.last_accessed);
            const avgDuration = Math.round((endpoint.avg_duration_ms || 0) * 100) / 100;
            const totalDuration = Math.round((endpoint.total_duration_ms || 0) * 100) / 100;

            row.innerHTML = `
                <div class="endpoint-path">${endpoint.path || 'Unknown'}</div>
                <div class="metric-number">${endpoint.request_count || 0}</div>
                <div class="metric-number">${avgDuration} ms</div>
                <div class="metric-number">${totalDuration} ms</div>
                <div class="time-ago">${lastAccessed}</div>
            `;

            tbody.appendChild(row);
        });
    }

    /**
     * 格式化运行时间
     */
    formatUptime(seconds) {
        if (seconds < 60) return `${seconds}s`;
        if (seconds < 3600) return `${Math.floor(seconds / 60)}m ${seconds % 60}s`;
        const hours = Math.floor(seconds / 3600);
        const minutes = Math.floor((seconds % 3600) / 60);
        return `${hours}h ${minutes}m`;
    }

    /**
     * 格式化时间距离
     */
    formatTimeAgo(timestamp) {
        if (!timestamp) return '未知';

        // timestamp是从程序启动开始的毫秒数
        const now = Date.now();
        const diffMs = now - timestamp;
        const diffSeconds = Math.floor(diffMs / 1000);

        if (diffSeconds < 60) return `${diffSeconds}秒前`;
        if (diffSeconds < 3600) return `${Math.floor(diffSeconds / 60)}分钟前`;
        if (diffSeconds < 86400) return `${Math.floor(diffSeconds / 3600)}小时前`;
        return `${Math.floor(diffSeconds / 86400)}天前`;
    }

    /**
     * 更新DOM元素值
     */
    updateElement(id, value) {
        const element = document.getElementById(id);
        if (element) {
            // 添加简单的动画效果
            element.style.transform = 'scale(1.05)';
            element.textContent = this.formatNumber(value);
            setTimeout(() => {
                element.style.transform = 'scale(1)';
            }, 200);
        }
    }

    /**
     * 格式化数字显示
     */
    formatNumber(num) {
        if (typeof num !== 'number') return num;

        if (num >= 1000000) {
            return (num / 1000000).toFixed(1) + 'M';
        } else if (num >= 1000) {
            return (num / 1000).toFixed(1) + 'K';
        } else {
            return num.toString();
        }
    }

    /**
     * 更新原始数据显示
     */
    updateRawData(data) {
        this.rawDataElement.textContent = JSON.stringify(data, null, 2);
    }

    /**
     * 更新时间戳
     */
    updateTimestamp() {
        const now = new Date();
        this.lastUpdateElement.textContent =
            `最后更新: ${now.toLocaleTimeString('zh-CN')}`;
    }

    /**
     * 安排重连
     */
    scheduleReconnect() {
        if (this.reconnectAttempts < this.maxReconnectAttempts) {
            this.reconnectAttempts++;
            console.log(`${this.reconnectDelay}ms后重连 (尝试 ${this.reconnectAttempts})`);

            setTimeout(() => {
                this.connect();
            }, this.reconnectDelay);

            this.updateStatus('connecting',
                `重连中... (${this.reconnectAttempts}/${this.maxReconnectAttempts})`);
        } else {
            console.log('WebSocket连接失败，自动切换到测试模式');
            this.updateStatus('connected', '前端测试模式 - 等待数据');

            // 自动切换到测试模式
            TestDataHandler.setupTestMode();
            TestDataHandler.notifyParentReady();

            // 显示初始的占位数据
            this.showInitialTestData();
        }
    }

    /**
     * 显示初始测试数据
     */
    showInitialTestData() {
        const initialData = {
            timestamp: Date.now(),
            server_info: {
                name: "my_server",
                version: "3.0.0",
                build: "Phase7-RealTimeMonitoring",
                uptime_seconds: 0
            },
            http_metrics: {
                total_requests: 0,
                active_connections: 0,
                average_response_time_ms: 0,
                requests_per_second: 0,
                status_codes: {
                    "2xx_success": 0,
                    "4xx_client_error": 0,
                    "5xx_server_error": 0
                },
                endpoints: []
            },
            system_metrics: {
                memory_usage_mb: 8.125,
                cpu_usage_percent: 5.2
            },
            websocket_metrics: {
                active_connections: 0,
                messages_sent: 0,
                messages_received: 0
            }
        };

        this.updateMetrics(initialData);
        this.updateRawData(initialData);
        this.updateTimestamp();
    }
}

/**
 * 测试数据处理器 - 用于前端测试模式
 */
class TestDataHandler {
    static setupTestMode() {
        // 监听来自父页面的测试数据（用于前端测试）
        window.addEventListener('message', (event) => {
            if (event.data && event.data.type === 'websocket-data') {
                // 模拟WebSocket数据接收
                const dashboard = window.dashboardInstance;
                if (dashboard) {
                    dashboard.updateMetrics(event.data.data);
                    dashboard.updateRawData(event.data.data);
                    dashboard.updateTimestamp();
                    dashboard.updateStatus('connected', '测试模式 - 已连接');
                }
            }
        });
    }

    static notifyParentReady() {
        // 通知父页面dashboard已准备就绪
        if (window.parent !== window) {
            window.parent.postMessage({ type: 'dashboard-ready' }, '*');
        }
    }
}

/**
 * 仪表盘初始化器
 */
class DashboardInitializer {
    static init() {
        // 页面加载完成后初始化
        document.addEventListener('DOMContentLoaded', () => {
            // 创建仪表盘实例
            window.dashboardInstance = new DashboardWebSocket();

            // 设置测试模式
            TestDataHandler.setupTestMode();

            // 通知父页面准备就绪
            TestDataHandler.notifyParentReady();

            console.log('Phase 7 实时监控仪表盘已初始化');
        });
    }
}

// 导出到全局作用域
window.DashboardWebSocket = DashboardWebSocket;
window.TestDataHandler = TestDataHandler;
window.DashboardInitializer = DashboardInitializer;

// 自动初始化
DashboardInitializer.init();
