#!/usr/bin/env python3
"""
HTTP压缩测试脚本
用于验证HTTP压缩中间件的功能
"""

import requests
import json
import gzip
import time

def test_compression():
    base_url = "http://localhost:9999"
    
    # 首先获取JWT token
    login_data = {"username": "admin", "password": "admin123"}
    login_response = requests.post(f"{base_url}/api/auth/login", json=login_data)
    
    if login_response.status_code != 200:
        print(f"登录失败: {login_response.text}")
        return
    
    token = login_response.json().get("token")
    headers = {"Authorization": f"Bearer {token}"}
    
    print("=== Phase 6.2 HTTP压缩测试 ===\n")
    
    # 测试1: 不支持压缩的请求
    print("测试1: 不支持压缩的请求")
    response1 = requests.get(f"{base_url}/api/protected/profile", headers=headers)
    print(f"状态码: {response1.status_code}")
    print(f"响应大小: {len(response1.content)} 字节")
    print(f"Content-Encoding: {response1.headers.get('Content-Encoding', '无')}")
    print(f"响应内容: {response1.text}")
    print()
    
    # 测试2: 支持gzip压缩的请求
    print("测试2: 支持gzip压缩的请求")
    headers_with_compression = headers.copy()
    headers_with_compression["Accept-Encoding"] = "gzip"
    
    response2 = requests.get(f"{base_url}/api/protected/profile", headers=headers_with_compression)
    print(f"状态码: {response2.status_code}")
    print(f"响应大小: {len(response2.content)} 字节")
    print(f"Content-Encoding: {response2.headers.get('Content-Encoding', '无')}")
    print(f"原始大小: {len(response2.text)} 字节 (解压后)")
    print(f"响应内容: {response2.text}")
    print()
    
    # 测试3: metrics端点 (数据更多)
    print("测试3: metrics端点压缩测试")
    
    # 不支持压缩
    metrics_response1 = requests.get(f"{base_url}/metrics")
    print(f"不压缩 - 状态码: {metrics_response1.status_code}")
    print(f"不压缩 - 响应大小: {len(metrics_response1.content)} 字节")
    print(f"不压缩 - Content-Encoding: {metrics_response1.headers.get('Content-Encoding', '无')}")
    
    # 支持压缩
    metrics_response2 = requests.get(f"{base_url}/metrics", headers={"Accept-Encoding": "gzip"})
    print(f"支持压缩 - 状态码: {metrics_response2.status_code}")
    print(f"支持压缩 - 响应大小: {len(metrics_response2.content)} 字节")
    print(f"支持压缩 - Content-Encoding: {metrics_response2.headers.get('Content-Encoding', '无')}")
    
    # 计算压缩比
    if metrics_response1.status_code == 200 and metrics_response2.status_code == 200:
        original_size = len(metrics_response1.content)
        compressed_size = len(metrics_response2.content)
        if metrics_response2.headers.get('Content-Encoding') == 'gzip':
            compression_ratio = compressed_size / original_size
            print(f"压缩比: {compression_ratio:.3f} ({(1-compression_ratio)*100:.1f}% 减少)")
        else:
            print("注意: 响应未被压缩，可能因为数据太小或不符合压缩条件")
    print()
    
    # 测试4: 多次请求增加metrics数据量
    print("测试4: 通过多次请求增加metrics数据量")
    for i in range(5):
        requests.get(f"{base_url}/api/protected/profile", headers=headers)
        time.sleep(0.1)
    
    # 再次测试metrics
    final_metrics = requests.get(f"{base_url}/metrics", headers={"Accept-Encoding": "gzip"})
    print(f"最终metrics - 状态码: {final_metrics.status_code}")
    print(f"最终metrics - 响应大小: {len(final_metrics.content)} 字节")
    print(f"最终metrics - Content-Encoding: {final_metrics.headers.get('Content-Encoding', '无')}")
    
    print("\n=== 压缩测试完成 ===")
    print("预期结果: 当响应数据 >= 1024字节且Content-Type为application/json或text/*时应启用压缩")

if __name__ == "__main__":
    test_compression()
