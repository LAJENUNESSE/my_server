#!/usr/bin/env python3
"""
Phase 7 前端测试服务器
提供静态文件服务，用于测试实时监控仪表盘
"""

import http.server
import socketserver
import os
import sys
from pathlib import Path

# 设置服务器端口
PORT = 8080

# 获取www目录的绝对路径
www_dir = Path(__file__).parent / "www"

class CustomHTTPRequestHandler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(www_dir), **kwargs)
    
    def end_headers(self):
        # 添加CORS头以支持跨域
        self.send_header('Access-Control-Allow-Origin', '*')
        self.send_header('Access-Control-Allow-Methods', 'GET, POST, OPTIONS')
        self.send_header('Access-Control-Allow-Headers', '*')
        super().end_headers()
    
    def log_message(self, format, *args):
        # 自定义日志格式
        print(f"[{self.log_date_time_string()}] {format % args}")

def main():
    print(f"🚀 Phase 7 前端测试服务器启动")
    print(f"📂 服务目录: {www_dir}")
    print(f"🌐 服务地址: http://localhost:{PORT}")
    print(f"📊 测试页面: http://localhost:{PORT}/test-frontend.html")
    print(f"📈 仪表盘: http://localhost:{PORT}/dashboard.html")
    print("=" * 60)
    
    # 检查www目录是否存在
    if not www_dir.exists():
        print(f"❌ 错误: www目录不存在: {www_dir}")
        sys.exit(1)
    
    # 检查必要文件是否存在
    required_files = ['dashboard.html', 'test-frontend.html']
    missing_files = []
    
    for file in required_files:
        if not (www_dir / file).exists():
            missing_files.append(file)
    
    if missing_files:
        print(f"❌ 缺少必要文件: {', '.join(missing_files)}")
        sys.exit(1)
    
    try:
        # 创建HTTP服务器
        with socketserver.TCPServer(("", PORT), CustomHTTPRequestHandler) as httpd:
            print(f"✅ 服务器成功启动在端口 {PORT}")
            print("按 Ctrl+C 停止服务器")
            httpd.serve_forever()
    
    except KeyboardInterrupt:
        print("\n⏹️  服务器已停止")
    except OSError as e:
        if e.errno == 98:  # Address already in use
            print(f"❌ 端口 {PORT} 已被占用，请尝试其他端口")
        else:
            print(f"❌ 服务器启动失败: {e}")
        sys.exit(1)

if __name__ == "__main__":
    main()
