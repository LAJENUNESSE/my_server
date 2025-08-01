/**
 * Phase 7 前端测试页面 JavaScript
 * 模拟数据生成和测试功能
 */

class MockDataGenerator {
    constructor() {
        this.simulationInterval = null;
        this.isSimulating = false;
        this.startTime = Date.now();

        // 初始化模拟数据
        this.mockData = {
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

        this.statistics = {
            totalRequests: 0,
            totalSimulations: 0,
            successRequests: 0,
            errorRequests: 0
        };
    }

    /**
     * 更新状态显示
     */
    updateStatus(message, type = 'info') {
        const statusElement = document.getElementById('status');
        if (statusElement) {
            statusElement.textContent = message;
            statusElement.className = `status ${type}`;
        }
    }

    /**
     * 更新统计信息
     */
    updateStatistics() {
        const statsElements = {
            totalRequests: document.getElementById('totalRequests'),
            totalSimulations: document.getElementById('totalSimulations'),
            successRequests: document.getElementById('successRequests'),
            errorRequests: document.getElementById('errorRequests')
        };

        Object.keys(statsElements).forEach(key => {
            const element = statsElements[key];
            if (element) {
                element.textContent = this.statistics[key];
            }
        });
    }

    /**
     * 生成随机端点
     */
    generateRandomEndpoint() {
        const methods = ['GET', 'POST', 'PUT', 'DELETE', 'PATCH'];
        const paths = [
            '/api/users', '/api/orders', '/api/products', '/api/auth',
            '/api/metrics', '/health', '/api/dashboard', '/api/settings',
            '/api/logs', '/api/reports', '/api/statistics', '/api/cache'
        ];
        return `${methods[Math.floor(Math.random() * methods.length)]} ${paths[Math.floor(Math.random() * paths.length)]}`;
    }

    /**
     * 模拟HTTP请求
     */
    simulateRequest(statusCode = 200, duration = null) {
        this.mockData.http_metrics.total_requests++;
        this.mockData.timestamp = Date.now();
        this.mockData.server_info.uptime_seconds = Math.floor((Date.now() - this.startTime) / 1000);

        // 随机响应时间
        const responseTime = duration || (Math.random() * 100 + 10);

        // 更新状态码统计
        if (statusCode >= 200 && statusCode < 300) {
            this.mockData.http_metrics.status_codes["2xx_success"]++;
            this.statistics.successRequests++;
        } else if (statusCode >= 400 && statusCode < 500) {
            this.mockData.http_metrics.status_codes["4xx_client_error"]++;
            this.statistics.errorRequests++;
        } else if (statusCode >= 500) {
            this.mockData.http_metrics.status_codes["5xx_server_error"]++;
            this.statistics.errorRequests++;
        }

        // 更新平均响应时间
        const totalRequests = this.mockData.http_metrics.total_requests;
        const currentAvg = this.mockData.http_metrics.average_response_time_ms;
        this.mockData.http_metrics.average_response_time_ms =
            (currentAvg * (totalRequests - 1) + responseTime) / totalRequests;

        // 计算QPS（简化计算）
        this.mockData.http_metrics.requests_per_second =
            Math.max(0, Math.random() * 20 + 5 + (this.isSimulating ? 10 : 0));

        // 更新活跃连接数
        this.mockData.http_metrics.active_connections =
            Math.floor(Math.random() * 50 + 10);

        // 更新端点统计
        const endpoint = this.generateRandomEndpoint();
        let endpointStat = this.mockData.http_metrics.endpoints.find(e => e.path === endpoint);

        if (!endpointStat) {
            endpointStat = {
                path: endpoint,
                request_count: 0,
                avg_duration_ms: 0,
                total_duration_ms: 0,
                last_accessed: Date.now(),
                status_codes: {}
            };
            this.mockData.http_metrics.endpoints.push(endpointStat);
        }

        endpointStat.request_count++;
        endpointStat.total_duration_ms += responseTime;
        endpointStat.avg_duration_ms = endpointStat.total_duration_ms / endpointStat.request_count;
        endpointStat.last_accessed = Date.now();
        endpointStat.status_codes[statusCode] = (endpointStat.status_codes[statusCode] || 0) + 1;

        // 更新系统指标
        this.mockData.system_metrics.cpu_usage_percent =
            Math.max(0, Math.min(100, Math.random() * 30 + 10 + (this.isSimulating ? 15 : 0)));
        this.mockData.system_metrics.memory_usage_mb += Math.random() * 2 - 1; // 缓慢增长
        this.mockData.system_metrics.memory_usage_mb = Math.max(1, this.mockData.system_metrics.memory_usage_mb);

        // 更新统计
        this.statistics.totalRequests++;
        this.updateStatistics();

        // 发送数据到dashboard iframe
        this.sendDataToDashboard(this.mockData);
    }

    /**
     * 发送数据到仪表盘iframe
     */
    sendDataToDashboard(data) {
        const iframe = document.querySelector('iframe');
        if (iframe && iframe.contentWindow) {
            try {
                iframe.contentWindow.postMessage({
                    type: 'websocket-data',
                    data: data
                }, '*');
            } catch (e) {
                console.log('无法直接发送数据到iframe，这是正常的跨域限制');
            }
        }
    }

    /**
     * 开始模拟
     */
    startSimulation() {
        if (this.isSimulating) return;

        this.isSimulating = true;
        this.updateStatus('模拟进行中... 每2秒生成一次请求', 'success');

        this.simulationInterval = setInterval(() => {
            // 随机生成不同类型的请求
            const rand = Math.random();
            if (rand < 0.7) {
                this.simulateSuccess();
            } else if (rand < 0.9) {
                this.simulateClientError();
            } else {
                this.simulateServerError();
            }
            this.statistics.totalSimulations++;
            this.updateStatistics();
        }, 2000);
    }

    /**
     * 停止模拟
     */
    stopSimulation() {
        if (this.simulationInterval) {
            clearInterval(this.simulationInterval);
            this.simulationInterval = null;
        }
        this.isSimulating = false;
        this.updateStatus('模拟已停止', 'warning');
    }

    /**
     * 模拟成功请求
     */
    simulateSuccess() {
        const statusCodes = [200, 201, 202, 204];
        const statusCode = statusCodes[Math.floor(Math.random() * statusCodes.length)];
        this.simulateRequest(statusCode, Math.random() * 50 + 10);
        this.updateStatus(`模拟成功请求: ${statusCode}`, 'success');
    }

    /**
     * 模拟客户端错误
     */
    simulateClientError() {
        const statusCodes = [400, 401, 403, 404, 422, 429];
        const statusCode = statusCodes[Math.floor(Math.random() * statusCodes.length)];
        this.simulateRequest(statusCode, Math.random() * 30 + 5);
        this.updateStatus(`模拟客户端错误: ${statusCode}`, 'warning');
    }

    /**
     * 模拟服务器错误
     */
    simulateServerError() {
        const statusCodes = [500, 502, 503, 504];
        const statusCode = statusCodes[Math.floor(Math.random() * statusCodes.length)];
        this.simulateRequest(statusCode, Math.random() * 200 + 100);
        this.updateStatus(`模拟服务器错误: ${statusCode}`, 'error');
    }

    /**
     * 模拟高负载
     */
    simulateHighLoad() {
        this.updateStatus('模拟高负载... 快速生成100个请求', 'warning');

        let count = 0;
        const highLoadInterval = setInterval(() => {
            this.simulateSuccess();
            count++;

            if (count >= 100) {
                clearInterval(highLoadInterval);
                this.updateStatus('高负载模拟完成', 'success');
            } else {
                this.updateStatus(`高负载模拟中... (${count}/100)`, 'warning');
            }
        }, 50);
    }

    /**
     * 重置数据
     */
    resetData() {
        this.stopSimulation();

        this.mockData = {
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

        this.statistics = {
            totalRequests: 0,
            totalSimulations: 0,
            successRequests: 0,
            errorRequests: 0
        };

        this.startTime = Date.now();
        this.updateStatus('数据已重置', 'success');
        this.updateStatistics();
        this.sendDataToDashboard(this.mockData);
    }
}

/**
 * 测试页面初始化器
 */
class TestPageInitializer {
    static init() {
        // 创建模拟数据生成器实例
        window.mockDataGenerator = new MockDataGenerator();

        // 绑定按钮事件
        this.bindEvents();

        // 监听来自iframe的消息
        this.setupMessageListener();

        // 页面加载完成后发送初始数据
        setTimeout(() => {
            window.mockDataGenerator.sendDataToDashboard(window.mockDataGenerator.mockData);
            window.mockDataGenerator.updateStatus('前端测试页面已加载，可以开始测试', 'success');
            window.mockDataGenerator.updateStatistics();
        }, 1000);

        console.log('Phase 7 前端测试页面已初始化');
    }

    static bindEvents() {
        // 绑定按钮点击事件
        const buttons = {
            'startSimulation': () => window.mockDataGenerator.startSimulation(),
            'stopSimulation': () => window.mockDataGenerator.stopSimulation(),
            'simulateSuccess': () => window.mockDataGenerator.simulateSuccess(),
            'simulateClientError': () => window.mockDataGenerator.simulateClientError(),
            'simulateServerError': () => window.mockDataGenerator.simulateServerError(),
            'simulateHighLoad': () => window.mockDataGenerator.simulateHighLoad(),
            'resetData': () => window.mockDataGenerator.resetData()
        };

        Object.keys(buttons).forEach(id => {
            const button = document.getElementById(id);
            if (button) {
                button.addEventListener('click', buttons[id]);
            }
        });
    }

    static setupMessageListener() {
        // 监听来自iframe的消息
        window.addEventListener('message', (event) => {
            if (event.data && event.data.type === 'dashboard-ready') {
                window.mockDataGenerator.sendDataToDashboard(window.mockDataGenerator.mockData);
            }
        });
    }
}

// 导出到全局作用域
window.MockDataGenerator = MockDataGenerator;
window.TestPageInitializer = TestPageInitializer;

// 页面加载完成后初始化
document.addEventListener('DOMContentLoaded', () => {
    TestPageInitializer.init();
});
