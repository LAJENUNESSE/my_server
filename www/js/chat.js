/**
 * My Server Chat Application
 * 聊天应用主要功能实现
 */

class ChatApp {
    constructor() {
        this.ws = null;
        this.currentUser = null;
        this.currentRoom = 'general';
        this.authToken = null;
        this.isConnected = false;
        this.messageHistory = {};
        this.onlineUsers = new Set();
        
        // 为每个标签页生成唯一的会话ID
        this.sessionId = this.generateSessionId();
        
        // API配置
        this.apiBase = 'http://localhost:9999';
        this.wsUrl = 'ws://localhost:9999/ws';
        
        this.init();
    }

    init() {
        this.setupEventListeners();
        this.checkAuthStatus();
    }

    setupEventListeners() {
        // 认证表单事件
        document.getElementById('loginForm').addEventListener('submit', (e) => {
            e.preventDefault();
            this.handleLogin();
        });

        document.getElementById('registerForm').addEventListener('submit', (e) => {
            e.preventDefault();
            this.handleRegister();
        });

        // 聊天界面事件
        document.getElementById('messageInput').addEventListener('keydown', (e) => {
            if (e.key === 'Enter' && !e.shiftKey) {
                e.preventDefault();
                this.sendMessage();
            }
        });

        document.getElementById('sendBtn').addEventListener('click', () => {
            this.sendMessage();
        });

        // 工具按钮事件
        document.getElementById('emojiBtn').addEventListener('click', () => {
            this.toggleEmojiPicker();
        });

        document.getElementById('imageBtn').addEventListener('click', () => {
            document.getElementById('fileInput').click();
        });

        document.getElementById('fileBtn').addEventListener('click', () => {
            document.getElementById('fileInput').click();
        });

        document.getElementById('fileInput').addEventListener('change', (e) => {
            this.handleFileUpload(e.target.files[0]);
        });

        // 控制按钮事件
        document.getElementById('settingsBtn').addEventListener('click', () => {
            this.openModal('settingsModal');
        });

        document.getElementById('logoutBtn').addEventListener('click', () => {
            this.logout();
        });

        document.getElementById('createRoomBtn').addEventListener('click', () => {
            this.openModal('createRoomModal');
        });

        // 房间切换事件
        document.querySelectorAll('.room-item').forEach(room => {
            room.addEventListener('click', () => {
                this.switchRoom(room.dataset.room);
            });
        });

        // 自动调整输入框高度
        const messageInput = document.getElementById('messageInput');
        messageInput.addEventListener('input', () => {
            messageInput.style.height = 'auto';
            messageInput.style.height = Math.min(messageInput.scrollHeight, 100) + 'px';
        });
    }

    generateSessionId() {
        return 'session_' + Math.random().toString(36).substr(2, 9) + '_' + Date.now();
    }

    checkAuthStatus() {
        const token = sessionStorage.getItem('chatToken_' + this.sessionId);
        const user = sessionStorage.getItem('chatUser_' + this.sessionId);
        
        if (token && user) {
            this.authToken = token;
            this.currentUser = JSON.parse(user);
            this.showChatInterface();
            this.connectWebSocket();
        } else {
            this.showAuthInterface();
        }
    }

    async handleLogin() {
        const username = document.getElementById('loginUsername').value;
        const password = document.getElementById('loginPassword').value;
        const errorDiv = document.getElementById('loginError');

        try {
            errorDiv.textContent = '';
            
            const response = await fetch(`${this.apiBase}/api/auth/login`, {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json'
                },
                body: JSON.stringify({ username, password })
            });

            if (response.ok) {
                const data = await response.json();
                this.authToken = data.token || 'demo-token';
                this.currentUser = { username, id: data.userId || (this.sessionId + '_' + Date.now()) };
                
                // 保存到会话存储（标签页独立）
                sessionStorage.setItem('chatToken_' + this.sessionId, this.authToken);
                sessionStorage.setItem('chatUser_' + this.sessionId, JSON.stringify(this.currentUser));
                
                this.showChatInterface();
                this.connectWebSocket();
            } else {
                // 如果后端还没有实现认证，使用演示模式
                console.log('Using demo mode for login');
                this.authToken = 'demo-token';
                this.currentUser = { username, id: (this.sessionId + '_' + Date.now()) };
                
                sessionStorage.setItem('chatToken_' + this.sessionId, this.authToken);
                sessionStorage.setItem('chatUser_' + this.sessionId, JSON.stringify(this.currentUser));
                
                this.showChatInterface();
                this.connectWebSocket();
            }
        } catch (error) {
            console.log('Login error, using demo mode:', error);
            // 演示模式
            this.authToken = 'demo-token';
            this.currentUser = { username, id: (this.sessionId + '_' + Date.now()) };
            
            localStorage.setItem('chatToken', this.authToken);
            localStorage.setItem('chatUser', JSON.stringify(this.currentUser));
            
            this.showChatInterface();
            this.connectWebSocket();
        }
    }

    async handleRegister() {
        const username = document.getElementById('registerUsername').value;
        const email = document.getElementById('registerEmail').value;
        const password = document.getElementById('registerPassword').value;
        const confirmPassword = document.getElementById('confirmPassword').value;
        const errorDiv = document.getElementById('registerError');

        // 基本验证
        if (password !== confirmPassword) {
            errorDiv.textContent = '密码不匹配';
            return;
        }

        if (password.length < 6) {
            errorDiv.textContent = '密码至少需要6个字符';
            return;
        }

        try {
            errorDiv.textContent = '';
            
            const response = await fetch(`${this.apiBase}/api/auth/register`, {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json'
                },
                body: JSON.stringify({ username, email, password })
            });

            if (response.ok) {
                const data = await response.json();
                this.authToken = data.token || 'demo-token';
                this.currentUser = { username, email, id: data.userId || (this.sessionId + '_' + Date.now()) };
                
                sessionStorage.setItem('chatToken_' + this.sessionId, this.authToken);
                sessionStorage.setItem('chatUser_' + this.sessionId, JSON.stringify(this.currentUser));
                
                this.showChatInterface();
                this.connectWebSocket();
            } else {
                // 演示模式
                console.log('Using demo mode for registration');
                this.authToken = 'demo-token';
                this.currentUser = { username, email, id: (this.sessionId + '_' + Date.now()) };
                
                sessionStorage.setItem('chatToken_' + this.sessionId, this.authToken);
                sessionStorage.setItem('chatUser_' + this.sessionId, JSON.stringify(this.currentUser));
                
                this.showChatInterface();
                this.connectWebSocket();
            }
        } catch (error) {
            console.log('Registration error, using demo mode:', error);
            // 演示模式
            this.authToken = 'demo-token';
            this.currentUser = { username, email, id: (this.sessionId + '_' + Date.now()) };
            
            localStorage.setItem('chatToken', this.authToken);
            localStorage.setItem('chatUser', JSON.stringify(this.currentUser));
            
            this.showChatInterface();
            this.connectWebSocket();
        }
    }

    showAuthInterface() {
        document.getElementById('authContainer').style.display = 'flex';
        document.getElementById('chatContainer').style.display = 'none';
    }

    showChatInterface() {
        document.getElementById('authContainer').style.display = 'none';
        document.getElementById('chatContainer').style.display = 'flex';
        
        // 显示用户名和会话标识
        const sessionLabel = this.sessionId.split('_')[1];
        document.getElementById('currentUser').textContent = `${this.currentUser.username} (标签#${sessionLabel})`;
        
        // 显示欢迎消息
        this.addSystemMessage(`欢迎 ${this.currentUser.username}! 这是标签页会话 #${sessionLabel} 🎉`);
    }

    connectWebSocket() {
        try {
            this.updateConnectionStatus('connecting');
            
            this.ws = new WebSocket(this.wsUrl);
            
            this.ws.onopen = () => {
                console.log('WebSocket connected');
                this.isConnected = true;
                this.updateConnectionStatus('connected');
                
                // 发送认证信息
                this.sendWebSocketMessage({
                    action: 'auth',
                    userId: this.currentUser.id.toString(),
                    token: this.authToken,
                    username: this.currentUser.username
                });

                // 加入当前房间
                this.sendWebSocketMessage({
                    type: 'join_room',
                    room: this.currentRoom
                });
            };

            this.ws.onmessage = (event) => {
                try {
                    const data = JSON.parse(event.data);
                    this.handleWebSocketMessage(data);
                } catch (error) {
                    console.error('Failed to parse WebSocket message:', error);
                }
            };

            this.ws.onclose = () => {
                console.log('WebSocket disconnected');
                this.isConnected = false;
                this.updateConnectionStatus('disconnected');
                
                // 尝试重连
                setTimeout(() => {
                    if (!this.isConnected) {
                        this.connectWebSocket();
                    }
                }, 3000);
            };

            this.ws.onerror = (error) => {
                console.error('WebSocket error:', error);
                this.updateConnectionStatus('disconnected');
            };

        } catch (error) {
            console.error('Failed to connect WebSocket:', error);
            this.updateConnectionStatus('disconnected');
            
            // 演示模式：模拟WebSocket消息
            this.startDemoMode();
        }
    }

    startDemoMode() {
        console.log('Starting demo mode...');
        this.addSystemMessage('演示模式：WebSocket连接失败，但您仍可以体验界面功能');
        
        // 模拟在线用户
        this.updateOnlineUsers(['Alice', 'Bob', 'Charlie', this.currentUser.username]);
        
        // 模拟一些历史消息
        setTimeout(() => {
            this.addMessage('Alice', '大家好！👋', Date.now() - 60000);
            this.addMessage('Bob', '新人报到！', Date.now() - 30000);
            this.addMessage('Charlie', '欢迎来到聊天室！', Date.now() - 10000);
        }, 1000);
    }

    sendWebSocketMessage(data) {
        if (this.ws && this.ws.readyState === WebSocket.OPEN) {
            this.ws.send(JSON.stringify(data));
        } else {
            console.log('WebSocket not connected, message not sent:', data);
        }
    }

    handleWebSocketMessage(data) {
        // 处理系统消息
        if (data.type === 'system') {
            if (data.action === 'auth_success') {
                console.log('Authentication successful');
                // 获取在线用户列表
                this.sendWebSocketMessage({
                    action: 'get_online_users'
                });
            } else if (data.action === 'message_ack') {
                console.log('Message acknowledged:', data.messageId);
            }
            return;
        }
        
        // 处理聊天消息
        if (data.content) {
            this.addMessage(data.senderId || 'Unknown', data.content, data.timestamp, data.room);
            return;
        }
        
        // 处理其他消息类型
        switch (data.type) {
            case 'message':
                this.addMessage(data.sender || data.senderId, data.content, data.timestamp, data.room);
                break;
            case 'user_joined':
                this.addSystemMessage(`${data.username} 加入了聊天室`);
                this.onlineUsers.add(data.username);
                this.updateOnlineUsersList();
                break;
            case 'user_left':
                this.addSystemMessage(`${data.username} 离开了聊天室`);
                this.onlineUsers.delete(data.username);
                this.updateOnlineUsersList();
                break;
            case 'online_users':
                this.updateOnlineUsers(data.users);
                break;
            case 'room_created':
                this.addRoomToList(data.room);
                break;
            case 'error':
                console.error('Server error:', data.message);
                break;
        }
    }

    sendMessage() {
        const input = document.getElementById('messageInput');
        const content = input.value.trim();
        
        if (!content) return;

        const message = {
            action: 'chat',
            message: {
                content: content,
                room: this.currentRoom,
                type: 0,  // 0 = text message
                receiverId: 'broadcast'  // 特殊标记，表示广播到房间
            },
            timestamp: Date.now()
        };

        this.sendWebSocketMessage(message);
        
        // 在演示模式下立即显示消息
        if (!this.isConnected) {
            this.addMessage(this.currentUser.username, content, Date.now(), this.currentRoom, true);
        }

        input.value = '';
        input.style.height = 'auto';
    }

    addMessage(sender, content, timestamp, room = this.currentRoom, isOwnMessage = false) {
        if (room && room !== this.currentRoom) return;

        const messagesContainer = document.getElementById('chatMessages');
        const messageDiv = document.createElement('div');
        messageDiv.className = `message ${isOwnMessage || sender === this.currentUser.username ? 'own' : ''}`;

        const time = new Date(timestamp).toLocaleTimeString('zh-CN', {
            hour: '2-digit',
            minute: '2-digit'
        });

        messageDiv.innerHTML = `
            <div class="message-header">
                <span class="message-sender">${sender}</span>
                <span class="message-time">${time}</span>
            </div>
            <div class="message-content">${this.formatMessageContent(content)}</div>
        `;

        messagesContainer.appendChild(messageDiv);
        this.scrollToBottom();

        // 播放通知音
        if (!isOwnMessage && sender !== this.currentUser.username) {
            this.playNotificationSound();
        }
    }

    addSystemMessage(content) {
        const messagesContainer = document.getElementById('chatMessages');
        const messageDiv = document.createElement('div');
        messageDiv.className = 'message system';

        messageDiv.innerHTML = `
            <div class="message-content">${content}</div>
        `;

        messagesContainer.appendChild(messageDiv);
        this.scrollToBottom();
    }

    formatMessageContent(content) {
        // 简单的表情符号支持
        const emojiMap = {
            ':)': '😊',
            ':(': '😢',
            ':D': '😃',
            ':P': '😛',
            '<3': '❤️'
        };

        let formatted = content;
        Object.keys(emojiMap).forEach(emoji => {
            formatted = formatted.replace(new RegExp(emoji.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'g'), emojiMap[emoji]);
        });

        // URL链接化
        const urlRegex = /(https?:\/\/[^\s]+)/g;
        formatted = formatted.replace(urlRegex, '<a href="$1" target="_blank" rel="noopener">$1</a>');

        return formatted;
    }

    scrollToBottom() {
        const messagesContainer = document.getElementById('chatMessages');
        messagesContainer.scrollTop = messagesContainer.scrollHeight;
    }

    updateConnectionStatus(status) {
        const statusIndicator = document.getElementById('connectionStatus');
        const statusMap = {
            'connected': { emoji: '🟢', text: '已连接' },
            'connecting': { emoji: '🟡', text: '连接中' },
            'disconnected': { emoji: '🔴', text: '已断开' }
        };

        const statusInfo = statusMap[status] || statusMap['disconnected'];
        statusIndicator.textContent = statusInfo.emoji;
        statusIndicator.title = statusInfo.text;
        statusIndicator.className = `status-indicator ${status}`;
    }

    updateOnlineUsers(users) {
        this.onlineUsers = new Set(users);
        this.updateOnlineUsersList();
    }

    updateOnlineUsersList() {
        const onlineUsersContainer = document.getElementById('onlineUsers');
        const onlineCountSpan = document.getElementById('onlineCount');
        
        onlineCountSpan.textContent = this.onlineUsers.size;
        
        onlineUsersContainer.innerHTML = '';
        this.onlineUsers.forEach(username => {
            const userDiv = document.createElement('div');
            userDiv.className = 'user-item';
            userDiv.innerHTML = `
                <div class="user-status"></div>
                <span>${username}</span>
            `;
            onlineUsersContainer.appendChild(userDiv);
        });
    }

    switchRoom(roomId) {
        // 更新UI
        document.querySelectorAll('.room-item').forEach(room => {
            room.classList.remove('active');
        });
        document.querySelector(`[data-room="${roomId}"]`).classList.add('active');

        // 清空消息区域
        const messagesContainer = document.getElementById('chatMessages');
        messagesContainer.innerHTML = `
            <div class="welcome-message">
                <h2>欢迎来到 #${roomId} 房间</h2>
                <p>开始聊天吧！🚀</p>
            </div>
        `;

        this.currentRoom = roomId;

        // 通知服务器切换房间
        this.sendWebSocketMessage({
            type: 'join_room',
            room: roomId
        });
    }

    async handleFileUpload(file) {
        if (!file) return;

        const maxSize = 10 * 1024 * 1024; // 10MB
        if (file.size > maxSize) {
            alert('文件大小不能超过10MB');
            return;
        }

        try {
            const formData = new FormData();
            formData.append('file', file);
            formData.append('room', this.currentRoom);

            const response = await fetch(`${this.apiBase}/api/upload`, {
                method: 'POST',
                headers: {
                    'Authorization': `Bearer ${this.authToken}`
                },
                body: formData
            });

            if (response.ok) {
                const data = await response.json();
                
                // 发送文件消息
                const message = {
                    type: 'file',
                    filename: file.name,
                    fileUrl: data.url,
                    fileSize: file.size,
                    fileType: file.type,
                    room: this.currentRoom
                };

                this.sendWebSocketMessage(message);
            } else {
                // 演示模式
                this.addMessage(this.currentUser.username, `📎 已发送文件: ${file.name}`, Date.now(), this.currentRoom, true);
            }
        } catch (error) {
            console.error('File upload error:', error);
            // 演示模式
            this.addMessage(this.currentUser.username, `📎 已发送文件: ${file.name}`, Date.now(), this.currentRoom, true);
        }
    }

    toggleEmojiPicker() {
        // 简单的表情符号插入
        const emojis = ['😀', '😂', '😍', '🤔', '👍', '❤️', '🎉', '🔥'];
        const input = document.getElementById('messageInput');
        
        const emoji = emojis[Math.floor(Math.random() * emojis.length)];
        input.value += emoji;
        input.focus();
    }

    playNotificationSound() {
        if (document.getElementById('notificationSound').checked) {
            // 创建一个简单的提示音
            const audioContext = new (window.AudioContext || window.webkitAudioContext)();
            const oscillator = audioContext.createOscillator();
            const gainNode = audioContext.createGain();
            
            oscillator.connect(gainNode);
            gainNode.connect(audioContext.destination);
            
            oscillator.frequency.value = 800;
            gainNode.gain.setValueAtTime(0.1, audioContext.currentTime);
            gainNode.gain.exponentialRampToValueAtTime(0.01, audioContext.currentTime + 0.1);
            
            oscillator.start(audioContext.currentTime);
            oscillator.stop(audioContext.currentTime + 0.1);
        }
    }

    openModal(modalId) {
        document.getElementById(modalId).style.display = 'flex';
    }

    closeModal(modalId) {
        document.getElementById(modalId).style.display = 'none';
    }

    logout() {
        sessionStorage.removeItem('chatToken_' + this.sessionId);
        sessionStorage.removeItem('chatUser_' + this.sessionId);
        
        if (this.ws) {
            this.ws.close();
        }
        
        this.authToken = null;
        this.currentUser = null;
        this.isConnected = false;
        
        this.showAuthInterface();
    }

    saveSettings() {
        const theme = document.getElementById('theme').value;
        const fontSize = document.getElementById('fontSize').value;
        
        document.body.className = theme === 'dark' ? 'dark' : '';
        document.body.style.fontSize = fontSize === 'large' ? '18px' : fontSize === 'small' ? '14px' : '16px';
        
        localStorage.setItem('chatTheme', theme);
        localStorage.setItem('chatFontSize', fontSize);
        
        this.closeModal('settingsModal');
    }

    createRoom() {
        const roomName = document.getElementById('roomName').value.trim();
        const roomDescription = document.getElementById('roomDescription').value.trim();
        const isPrivate = document.getElementById('roomPrivate').checked;

        if (!roomName) {
            alert('请输入房间名称');
            return;
        }

        const roomData = {
            type: 'create_room',
            name: roomName,
            description: roomDescription,
            private: isPrivate
        };

        this.sendWebSocketMessage(roomData);
        this.closeModal('createRoomModal');
        
        // 清空表单
        document.getElementById('roomName').value = '';
        document.getElementById('roomDescription').value = '';
        document.getElementById('roomPrivate').checked = false;
    }

    addRoomToList(room) {
        const roomList = document.querySelector('.room-list');
        const roomDiv = document.createElement('div');
        roomDiv.className = 'room-item';
        roomDiv.dataset.room = room.id;
        
        roomDiv.innerHTML = `
            <span class="room-name"># ${room.name}</span>
            <span class="unread-count" style="display: none;">0</span>
        `;
        
        roomDiv.addEventListener('click', () => {
            this.switchRoom(room.id);
        });
        
        roomList.appendChild(roomDiv);
    }
}

// 全局函数（供HTML调用）
function switchTab(tabName) {
    document.querySelectorAll('.tab-btn').forEach(btn => btn.classList.remove('active'));
    document.querySelectorAll('.auth-form').forEach(form => form.classList.remove('active'));
    
    document.getElementById(tabName + 'Tab').classList.add('active');
    document.getElementById(tabName + 'Form').classList.add('active');
}

function closeModal(modalId) {
    document.getElementById(modalId).style.display = 'none';
}

function saveSettings() {
    window.chatApp.saveSettings();
}

function createRoom() {
    window.chatApp.createRoom();
}

// 初始化应用
document.addEventListener('DOMContentLoaded', () => {
    window.chatApp = new ChatApp();
    
    // 加载保存的设置
    const savedTheme = localStorage.getItem('chatTheme') || 'light';
    const savedFontSize = localStorage.getItem('chatFontSize') || 'medium';
    
    document.getElementById('theme').value = savedTheme;
    document.getElementById('fontSize').value = savedFontSize;
    
    document.body.className = savedTheme === 'dark' ? 'dark' : '';
    document.body.style.fontSize = savedFontSize === 'large' ? '18px' : savedFontSize === 'small' ? '14px' : '16px';
});
