/**
 * My C++ Server 主页 JavaScript
 * 处理导航、动画和用户交互
 */

class IndexPageManager {
    constructor() {
        this.init();
    }

    /**
     * 初始化页面功能
     */
    init() {
        this.setupNavigation();
        this.setupAnimations();
        this.checkServerStatus();
        this.setupAccessibilityFeatures();
        
        console.log('My C++ Server 主页已初始化');
    }

    /**
     * 设置导航功能
     */
    setupNavigation() {
        // 为所有导航链接添加点击追踪
        const navLinks = document.querySelectorAll('.nav-link');
        
        navLinks.forEach(link => {
            link.addEventListener('click', (e) => {
                this.trackNavigation(link.textContent.trim(), link.href);
                
                // 添加点击动画效果
                link.style.transform = 'scale(0.95)';
                setTimeout(() => {
                    link.style.transform = '';
                }, 150);
            });

            // 添加键盘导航支持
            link.addEventListener('keydown', (e) => {
                if (e.key === 'Enter' || e.key === ' ') {
                    e.preventDefault();
                    link.click();
                }
            });
        });

        // 高亮当前页面（如果适用）
        this.highlightCurrentPage();
    }

    /**
     * 设置页面动画
     */
    setupAnimations() {
        // 延迟显示功能列表，创建渐进式加载效果
        const featureLists = document.querySelectorAll('.feature-list');
        
        featureLists.forEach((list, index) => {
            list.style.opacity = '0';
            list.style.transform = 'translateY(20px)';
            
            setTimeout(() => {
                list.style.transition = 'all 0.6s ease-out';
                list.style.opacity = '1';
                list.style.transform = 'translateY(0)';
            }, 200 * (index + 1));
        });

        // 鼠标悬停时的微动画
        const cards = document.querySelectorAll('.nav-menu, main');
        cards.forEach(card => {
            card.addEventListener('mouseenter', () => {
                card.style.transform = 'translateY(-2px)';
            });
            
            card.addEventListener('mouseleave', () => {
                card.style.transform = 'translateY(0)';
            });
        });
    }

    /**
     * 检查服务器状态
     */
    async checkServerStatus() {
        try {
            // 尝试ping health端点
            const response = await fetch('/health', {
                method: 'GET',
                timeout: 5000
            });
            
            if (response.ok) {
                this.showServerStatus('online', '服务器运行正常');
            } else {
                this.showServerStatus('warning', '服务器响应异常');
            }
        } catch (error) {
            this.showServerStatus('offline', '无法连接到服务器');
        }
    }

    /**
     * 显示服务器状态
     */
    showServerStatus(status, message) {
        // 创建状态指示器
        const statusIndicator = document.createElement('div');
        statusIndicator.className = `server-status ${status}`;
        statusIndicator.innerHTML = `
            <span class="status-icon">●</span>
            <span class="status-text">${message}</span>
        `;

        // 添加到导航菜单
        const navMenu = document.querySelector('.nav-menu');
        if (navMenu && !navMenu.querySelector('.server-status')) {
            navMenu.appendChild(statusIndicator);
        }

        // 添加对应的CSS样式
        this.addStatusStyles();
    }

    /**
     * 添加状态指示器样式
     */
    addStatusStyles() {
        const style = document.createElement('style');
        style.textContent = `
            .server-status {
                display: flex;
                align-items: center;
                gap: 8px;
                margin-top: 15px;
                padding: 8px 12px;
                border-radius: 6px;
                font-size: 0.9rem;
                font-weight: 500;
            }
            
            .server-status.online {
                background: rgba(40, 167, 69, 0.1);
                border: 1px solid rgba(40, 167, 69, 0.3);
                color: #155724;
            }
            
            .server-status.warning {
                background: rgba(253, 126, 20, 0.1);
                border: 1px solid rgba(253, 126, 20, 0.3);
                color: #856404;
            }
            
            .server-status.offline {
                background: rgba(220, 53, 69, 0.1);
                border: 1px solid rgba(220, 53, 69, 0.3);
                color: #721c24;
            }
            
            .status-icon {
                font-size: 1.2rem;
            }
            
            .server-status.online .status-icon {
                color: #28a745;
                animation: pulse 2s infinite;
            }
            
            .server-status.warning .status-icon {
                color: #fd7e14;
            }
            
            .server-status.offline .status-icon {
                color: #dc3545;
            }
            
            @keyframes pulse {
                0%, 100% { opacity: 1; }
                50% { opacity: 0.5; }
            }
        `;
        document.head.appendChild(style);
    }

    /**
     * 追踪导航点击
     */
    trackNavigation(linkText, url) {
        console.log(`导航点击: ${linkText} -> ${url}`);
        
        // 这里可以添加分析代码，比如Google Analytics
        if (typeof gtag !== 'undefined') {
            gtag('event', 'navigation_click', {
                'link_text': linkText,
                'link_url': url
            });
        }
    }

    /**
     * 高亮当前页面
     */
    highlightCurrentPage() {
        const currentPath = window.location.pathname;
        const navLinks = document.querySelectorAll('.nav-link');
        
        navLinks.forEach(link => {
            const linkPath = new URL(link.href).pathname;
            if (linkPath === currentPath || (currentPath === '/' && linkPath === '/')) {
                link.style.background = 'linear-gradient(135deg, #495057, #343a40)';
                link.setAttribute('aria-current', 'page');
            }
        });
    }

    /**
     * 设置无障碍功能
     */
    setupAccessibilityFeatures() {
        // 跳过导航链接
        const skipLink = document.createElement('a');
        skipLink.href = '#main-content';
        skipLink.textContent = '跳过导航';
        skipLink.className = 'skip-link';
        document.body.insertBefore(skipLink, document.body.firstChild);

        // 为主要内容添加ID
        const main = document.querySelector('main');
        if (main) {
            main.id = 'main-content';
        }

        // 添加跳过链接样式
        const style = document.createElement('style');
        style.textContent = `
            .skip-link {
                position: absolute;
                top: -40px;
                left: 6px;
                background: #000;
                color: #fff;
                padding: 8px;
                text-decoration: none;
                border-radius: 4px;
                z-index: 1000;
            }
            
            .skip-link:focus {
                top: 6px;
            }
        `;
        document.head.appendChild(style);
    }

    /**
     * 获取页面统计信息
     */
    getPageStats() {
        return {
            loadTime: Date.now() - performance.navigationStart,
            userAgent: navigator.userAgent,
            screenSize: `${screen.width}x${screen.height}`,
            viewportSize: `${window.innerWidth}x${window.innerHeight}`,
            timestamp: new Date().toISOString()
        };
    }
}

/**
 * 页面初始化器
 */
class PageInitializer {
    static init() {
        // DOM 加载完成后初始化
        if (document.readyState === 'loading') {
            document.addEventListener('DOMContentLoaded', () => {
                new IndexPageManager();
            });
        } else {
            new IndexPageManager();
        }
    }
}

// 导出到全局作用域
window.IndexPageManager = IndexPageManager;
window.PageInitializer = PageInitializer;

// 自动初始化
PageInitializer.init();
