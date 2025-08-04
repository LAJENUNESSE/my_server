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
