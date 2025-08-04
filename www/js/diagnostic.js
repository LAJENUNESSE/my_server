/**
 * 诊断工具 JavaScript
 * 系统连接和功能测试
 */

class DiagnosticManager {
    constructor() {
        this.tests = new Map();
        this.results = new Map();
        this.isRunning = false;
        this.init();
    }

    /**
     * 初始化诊断工具
     */
    init() {
        this.setupTests();
        this.bindEvents();
        this.updateUI();
        
        console.log('诊断工具已初始化');
    }

    /**
     * 设置测试套件
     */
    setupTests() {
        // HTTP服务器连接测试
        this.tests.set('http-server', {
            name: 'HTTP服务器连接',
            description: '测试HTTP服务器是否正常响应',
            icon: '🌐',
            async run() {
                const startTime = Date.now();
                
                try {
                    const response = await fetch('/', {
                        method: 'HEAD',
                        cache: 'no-cache'
                    });
                    
                    const duration = Date.now() - startTime;
                    
                    return {
                        success: response.ok,
                        message: response.ok 
                            ? `HTTP服务器响应正常 (${duration}ms)` 
                            : `HTTP响应错误: ${response.status}`,
                        details: {
                            status: response.status,
                            statusText: response.statusText,
                            duration: duration,
                            headers: Object.fromEntries(response.headers.entries())
                        }
                    };
                } catch (error) {
                    return {
                        success: false,
                        message: `HTTP连接失败: ${error.message}`,
                        details: { error: error.toString() }
                    };
                }
            }
        });

        // WebSocket连接测试
        this.tests.set('websocket', {
            name: 'WebSocket连接',
            description: '测试WebSocket服务器连接能力',
            icon: '🔌',
            async run() {
                return new Promise((resolve) => {
                    const startTime = Date.now();
                    const wsUrl = `ws://${window.location.hostname}:9999/ws`;
                    
                    try {
                        const ws = new WebSocket(wsUrl);
                        
                        const timeout = setTimeout(() => {
                            ws.close();
                            resolve({
                                success: false,
                                message: 'WebSocket连接超时 (5秒)',
                                details: { 
                                    url: wsUrl,
                                    duration: Date.now() - startTime,
                                    readyState: ws.readyState
                                }
                            });
                        }, 5000);

                        ws.onopen = () => {
                            clearTimeout(timeout);
                            const duration = Date.now() - startTime;
                            ws.close();
                            
                            resolve({
                                success: true,
                                message: `WebSocket连接成功 (${duration}ms)`,
                                details: {
                                    url: wsUrl,
                                    duration: duration,
                                    protocol: ws.protocol
                                }
                            });
                        };

                        ws.onerror = () => {
                            clearTimeout(timeout);
                            resolve({
                                success: false,
                                message: 'WebSocket连接错误',
                                details: {
                                    url: wsUrl,
                                    duration: Date.now() - startTime,
                                    readyState: ws.readyState
                                }
                            });
                        };

                        ws.onclose = (event) => {
                            if (!timeout._cleared) {
                                clearTimeout(timeout);
                                resolve({
                                    success: false,
                                    message: `WebSocket连接关闭: ${event.code}`,
                                    details: {
                                        url: wsUrl,
                                        code: event.code,
                                        reason: event.reason,
                                        duration: Date.now() - startTime
                                    }
                                });
                            }
                        };
                    } catch (error) {
                        resolve({
                            success: false,
                            message: `WebSocket创建失败: ${error.message}`,
                            details: { error: error.toString() }
                        });
                    }
                });
            }
        });

        // 健康检查端点测试
        this.tests.set('health-check', {
            name: '健康检查端点',
            description: '测试/health和/ready端点响应',
            icon: '💚',
            async run() {
                const endpoints = ['/health', '/ready'];
                const results = {};
                
                for (const endpoint of endpoints) {
                    const startTime = Date.now();
                    
                    try {
                        const response = await fetch(endpoint, {
                            cache: 'no-cache'
                        });
                        
                        const duration = Date.now() - startTime;
                        const text = await response.text();
                        
                        results[endpoint] = {
                            success: response.ok,
                            status: response.status,
                            duration: duration,
                            body: text
                        };
                    } catch (error) {
                        results[endpoint] = {
                            success: false,
                            error: error.message,
                            duration: Date.now() - startTime
                        };
                    }
                }
                
                const allSuccess = Object.values(results).every(r => r.success);
                
                return {
                    success: allSuccess,
                    message: allSuccess 
                        ? '所有健康检查端点正常' 
                        : '部分健康检查端点异常',
                    details: results
                };
            }
        });

        // 静态资源加载测试
        this.tests.set('static-resources', {
            name: '静态资源加载',
            description: '测试CSS、JS等静态资源加载',
            icon: '📦',
            async run() {
                const resources = [
                    '/css/dashboard.css',
                    '/css/test-frontend.css',
                    '/js/dashboard.js',
                    '/js/test-frontend.js'
                ];
                
                const results = {};
                
                for (const resource of resources) {
                    const startTime = Date.now();
                    
                    try {
                        const response = await fetch(resource, {
                            method: 'HEAD',
                            cache: 'no-cache'
                        });
                        
                        const duration = Date.now() - startTime;
                        
                        results[resource] = {
                            success: response.ok,
                            status: response.status,
                            duration: duration,
                            size: response.headers.get('content-length'),
                            type: response.headers.get('content-type')
                        };
                    } catch (error) {
                        results[resource] = {
                            success: false,
                            error: error.message,
                            duration: Date.now() - startTime
                        };
                    }
                }
                
                const successCount = Object.values(results).filter(r => r.success).length;
                const totalCount = Object.keys(results).length;
                
                return {
                    success: successCount === totalCount,
                    message: `静态资源加载: ${successCount}/${totalCount} 成功`,
                    details: results
                };
            }
        });

        // 页面功能测试
        this.tests.set('page-functionality', {
            name: '页面功能测试',
            description: '测试各个页面是否能正常加载',
            icon: '🔍',
            async run() {
                const pages = [
                    '/',
                    '/dashboard.html',
                    '/test-frontend.html',
                    '/compression-test.html'
                ];
                
                const results = {};
                
                for (const page of pages) {
                    const startTime = Date.now();
                    
                    try {
                        const response = await fetch(page, {
                            cache: 'no-cache'
                        });
                        
                        const duration = Date.now() - startTime;
                        
                        results[page] = {
                            success: response.ok,
                            status: response.status,
                            duration: duration,
                            size: response.headers.get('content-length')
                        };
                    } catch (error) {
                        results[page] = {
                            success: false,
                            error: error.message,
                            duration: Date.now() - startTime
                        };
                    }
                }
                
                const successCount = Object.values(results).filter(r => r.success).length;
                const totalCount = Object.keys(results).length;
                
                return {
                    success: successCount === totalCount,
                    message: `页面加载: ${successCount}/${totalCount} 成功`,
                    details: results
                };
            }
        });
    }

    /**
     * 绑定事件
     */
    bindEvents() {
        // 为每个测试卡片添加事件监听
        this.tests.forEach((test, testId) => {
            const button = document.getElementById(`test-${testId}`);
            if (button) {
                button.addEventListener('click', () => this.runSingleTest(testId));
            }
        });

        // 运行所有测试按钮
        const runAllButton = document.getElementById('run-all-tests');
        if (runAllButton) {
            runAllButton.addEventListener('click', () => this.runAllTests());
        }

        // 清除结果按钮
        const clearButton = document.getElementById('clear-results');
        if (clearButton) {
            clearButton.addEventListener('click', () => this.clearResults());
        }
    }

    /**
     * 运行单个测试
     */
    async runSingleTest(testId) {
        if (this.isRunning) return;
        
        const test = this.tests.get(testId);
        if (!test) return;

        this.setTestStatus(testId, 'testing');
        this.logMessage(`开始测试: ${test.name}`);

        try {
            const result = await test.run();
            this.results.set(testId, result);
            
            this.setTestStatus(testId, result.success ? 'success' : 'error');
            this.showTestResult(testId, result);
            
            this.logMessage(`测试完成: ${test.name} - ${result.success ? '成功' : '失败'}`);
        } catch (error) {
            const result = {
                success: false,
                message: `测试执行异常: ${error.message}`,
                details: { error: error.toString() }
            };
            
            this.results.set(testId, result);
            this.setTestStatus(testId, 'error');
            this.showTestResult(testId, result);
            
            this.logMessage(`测试异常: ${test.name} - ${error.message}`);
        }
    }

    /**
     * 运行所有测试
     */
    async runAllTests() {
        if (this.isRunning) return;
        
        this.isRunning = true;
        this.clearResults();
        this.logMessage('开始运行所有测试...');

        for (const [testId] of this.tests) {
            await this.runSingleTest(testId);
            // 测试间隔500ms
            await new Promise(resolve => setTimeout(resolve, 500));
        }

        this.isRunning = false;
        this.logMessage('所有测试完成！');
        this.updateSummary();
    }

    /**
     * 设置测试状态
     */
    setTestStatus(testId, status) {
        const indicator = document.querySelector(`#test-${testId}-status`);
        if (indicator) {
            indicator.className = `status-indicator ${status}`;
            
            const icons = {
                idle: '⚪',
                testing: '🔄',
                success: '✅',
                error: '❌'
            };
            
            const messages = {
                idle: '待测试',
                testing: '测试中...',
                success: '通过',
                error: '失败'
            };
            
            indicator.innerHTML = `
                <span class="icon ${status === 'testing' ? 'loading' : ''}">${icons[status]}</span>
                <span>${messages[status]}</span>
            `;
        }

        const button = document.getElementById(`test-${testId}`);
        if (button) {
            button.disabled = status === 'testing';
        }
    }

    /**
     * 显示测试结果
     */
    showTestResult(testId, result) {
        const resultDiv = document.getElementById(`result-${testId}`);
        if (resultDiv) {
            resultDiv.className = `test-result show ${result.success ? 'success' : 'error'}`;
            resultDiv.innerHTML = `
                <div><strong>结果:</strong> ${result.message}</div>
                ${result.details ? `<div><strong>详情:</strong><pre>${JSON.stringify(result.details, null, 2)}</pre></div>` : ''}
            `;
        }
    }

    /**
     * 记录消息到时间线
     */
    logMessage(message) {
        const timeline = document.getElementById('timeline');
        if (timeline) {
            const entry = document.createElement('div');
            entry.className = 'timeline-entry';
            entry.innerHTML = `
                <span class="timestamp">[${new Date().toLocaleTimeString()}]</span>
                ${message}
            `;
            timeline.appendChild(entry);
            timeline.scrollTop = timeline.scrollHeight;
        }
    }

    /**
     * 清除所有结果
     */
    clearResults() {
        this.results.clear();
        
        // 重置所有状态指示器
        this.tests.forEach((_, testId) => {
            this.setTestStatus(testId, 'idle');
            
            const resultDiv = document.getElementById(`result-${testId}`);
            if (resultDiv) {
                resultDiv.className = 'test-result';
                resultDiv.innerHTML = '';
            }
        });

        // 清空时间线
        const timeline = document.getElementById('timeline');
        if (timeline) {
            timeline.innerHTML = '';
        }

        this.logMessage('结果已清除');
    }

    /**
     * 更新测试摘要
     */
    updateSummary() {
        const total = this.tests.size;
        const passed = Array.from(this.results.values()).filter(r => r.success).length;
        const failed = total - passed;
        
        this.logMessage(`测试摘要: 总计 ${total}, 通过 ${passed}, 失败 ${failed}`);
    }

    /**
     * 更新UI
     */
    updateUI() {
        // 初始化所有状态指示器
        this.tests.forEach((_, testId) => {
            this.setTestStatus(testId, 'idle');
        });

        this.logMessage('诊断工具已就绪');
    }
}

/**
 * 页面初始化器
 */
class DiagnosticInitializer {
    static init() {
        document.addEventListener('DOMContentLoaded', () => {
            window.diagnosticManager = new DiagnosticManager();
            console.log('诊断工具页面已初始化');
        });
    }
}

// 导出到全局作用域
window.DiagnosticManager = DiagnosticManager;
window.DiagnosticInitializer = DiagnosticInitializer;

// 自动初始化
DiagnosticInitializer.init();


/**
 * =================================================================================
 * MIGRATED FROM test-frontend.js
 * =================================================================================
 */

/**
 * 模拟数据生成和测试功能
 */
class MockDataGenerator {
    constructor(diagnosticManager) {
        this.diagnosticManager = diagnosticManager; // 用于记录日志
        this.simulationInterval = null;
        this.isSimulating = false;
        this.startTime = Date.now();
        this.iframe = null; // 在init中设置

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

    init() {
        this.iframe = document.querySelector('#dashboard-iframe');
        this.setupMessageListener();
        this.updateStatus('数据模拟器已就绪', 'success');
        this.updateStatistics();
         // 页面加载完成后发送初始数据
        setTimeout(() => {
            this.sendDataToDashboard(this.mockData);
        }, 1000);
    }

    /**
     * 更新状态显示 (现在记录到诊断时间线)
     */
    updateStatus(message, type = 'info') {
        this.diagnosticManager.logMessage(`[数据模拟器] ${message}`);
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

        const responseTime = duration || (Math.random() * 100 + 10);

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

        const totalRequests = this.mockData.http_metrics.total_requests;
        const currentAvg = this.mockData.http_metrics.average_response_time_ms;
        this.mockData.http_metrics.average_response_time_ms =
            (currentAvg * (totalRequests - 1) + responseTime) / totalRequests;

        this.mockData.http_metrics.requests_per_second =
            Math.max(0, Math.random() * 20 + 5 + (this.isSimulating ? 10 : 0));

        this.mockData.http_metrics.active_connections =
            Math.floor(Math.random() * 50 + 10);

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

        this.mockData.system_metrics.cpu_usage_percent =
            Math.max(0, Math.min(100, Math.random() * 30 + 10 + (this.isSimulating ? 15 : 0)));
        this.mockData.system_metrics.memory_usage_mb += Math.random() * 2 - 1;
        this.mockData.system_metrics.memory_usage_mb = Math.max(1, this.mockData.system_metrics.memory_usage_mb);

        this.statistics.totalRequests++;
        this.updateStatistics();
        this.sendDataToDashboard(this.mockData);
    }

    /**
     * 发送数据到仪表盘iframe
     */
    sendDataToDashboard(data) {
        if (this.iframe && this.iframe.contentWindow) {
            try {
                this.iframe.contentWindow.postMessage({
                    type: 'websocket-data',
                    data: data
                }, '*');
            } catch (e) {
                console.error('无法发送数据到iframe:', e);
            }
        }
    }

    setupMessageListener() {
        window.addEventListener('message', (event) => {
            if (event.data && event.data.type === 'dashboard-ready') {
                this.sendDataToDashboard(this.mockData);
            }
        });
    }

    /**
     * 开始模拟
     */
    startSimulation() {
        if (this.isSimulating) return;
        this.isSimulating = true;
        this.updateStatus('模拟进行中... 每2秒生成一次请求', 'success');
        this.simulationInterval = setInterval(() => {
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
            server_info: { name: "my_server", version: "3.0.0", build: "Phase7-RealTimeMonitoring", uptime_seconds: 0 },
            http_metrics: { total_requests: 0, active_connections: 0, average_response_time_ms: 0, requests_per_second: 0, status_codes: { "2xx_success": 0, "4xx_client_error": 0, "5xx_server_error": 0 }, endpoints: [] },
            system_metrics: { memory_usage_mb: 8.125, cpu_usage_percent: 5.2 },
            websocket_metrics: { active_connections: 0, messages_sent: 0, messages_received: 0 }
        };
        this.statistics = { totalRequests: 0, totalSimulations: 0, successRequests: 0, errorRequests: 0 };
        this.startTime = Date.now();
        this.updateStatus('数据已重置', 'success');
        this.updateStatistics();
        this.sendDataToDashboard(this.mockData);
    }
}


/**
 * =================================================================================
 * MODIFICATIONS to DiagnosticManager
 * =================================================================================
 */

class DiagnosticManager {
    constructor() {
        this.tests = new Map();
        this.results = new Map();
        this.isRunning = false;

        // 新增：实例化数据生成器
        this.mockDataGenerator = new MockDataGenerator(this);

        this.init();
    }

    /**
     * 初始化诊断工具
     */
    init() {
        this.setupTests();
        this.bindEvents();
        this.updateUI();

        // 新增：初始化数据生成器
        this.mockDataGenerator.init();

        console.log('诊断工具已初始化');
    }
// ...
    /**
     * 绑定事件
     */
    bindEvents() {
        // 为每个测试卡片添加事件监听
        this.tests.forEach((test, testId) => {
            const button = document.getElementById(`test-${testId}`);
            if (button) {
                button.addEventListener('click', () => this.runSingleTest(testId));
            }
        });

        // 运行所有测试按钮
        const runAllButton = document.getElementById('run-all-tests');
        if (runAllButton) {
            runAllButton.addEventListener('click', () => this.runAllTests());
        }

        // 清除结果按钮
        const clearButton = document.getElementById('clear-results');
        if (clearButton) {
            clearButton.addEventListener('click', () => this.clearResults());
        }

        // 新增：绑定数据模拟器按钮事件
        const simButtons = {
            'startSimulation': () => this.mockDataGenerator.startSimulation(),
            'stopSimulation': () => this.mockDataGenerator.stopSimulation(),
            'simulateSuccess': () => this.mockDataGenerator.simulateSuccess(),
            'simulateClientError': () => this.mockDataGenerator.simulateClientError(),
            'simulateServerError': () => this.mockDataGenerator.simulateServerError(),
            'simulateHighLoad': () => this.mockDataGenerator.simulateHighLoad(),
            'resetData': () => this.mockDataGenerator.resetData()
        };

        Object.keys(simButtons).forEach(id => {
            const button = document.getElementById(id);
            if (button) {
                button.addEventListener('click', simButtons[id]);
            }
        });
    }
// ...
