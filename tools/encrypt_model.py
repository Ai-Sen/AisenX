#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
AisenX 模型加密工具
将 .onnx 文件加密为 .aism 格式
"""

import sys
import os

# 加密密钥 (与 aes_crypto.cpp 中一致)
KEY = [
    0x4A, 0x6F, 0x21, 0xE9, 0x57, 0x93, 0x1C, 0x8D,
    0xA3, 0xF2, 0x0B, 0x77, 0x5E, 0x49, 0x88, 0xC2,
    0x36, 0x14, 0xDA, 0xAF, 0x62, 0x7B, 0x3F, 0x0C,
    0x99, 0xD5, 0xE8, 0x41, 0x1A, 0x65, 0xC0, 0xFE,
    0x7D, 0x23, 0xB1, 0x86, 0x44, 0xF0, 0x3A, 0x95,
    0xEC, 0x1D, 0x68, 0xA4, 0x52, 0x8B, 0xCF, 0x03,
    0x9E, 0x47, 0xD6, 0x29, 0x71, 0xBA, 0x35, 0xF8,
    0x0D, 0x63, 0xAC, 0x10, 0x84, 0x5F, 0x97, 0x2E
]

def rotate_left(val, n, bits=8):
    """循环左移"""
    n = n % bits
    return ((val << n) | (val >> (bits - n))) & 0xFF

def rotate_right(val, n, bits=8):
    """循环右移"""
    n = n % bits
    return ((val >> n) | (val << (bits - n))) & 0xFF

def transform_bytes(data, encrypt=True):
    """加密/解密数据"""
    result = bytearray(data)
    for i in range(len(result)):
        k = KEY[i % 64]
        if encrypt:
            # 加密: XOR -> 循环左移3位 -> XOR
            result[i] = result[i] ^ k
            result[i] = rotate_left(result[i], 3)
            result[i] = result[i] ^ KEY[(i + 32) % 64]
        else:
            # 解密: XOR -> 循环右移3位 -> XOR
            result[i] = result[i] ^ KEY[(i + 32) % 64]
            result[i] = rotate_right(result[i], 3)
            result[i] = result[i] ^ k
    return bytes(result)

def encrypt_file(input_path, output_path=None):
    """加密文件"""
    if not os.path.exists(input_path):
        print(f"错误: 文件不存在 - {input_path}")
        return False

    # 默认输出文件名: 将 .onnx 替换为 .aism
    if output_path is None:
        base, ext = os.path.splitext(input_path)
        output_path = base + ".aism"

    try:
        # 读取文件
        with open(input_path, 'rb') as f:
            data = f.read()

        # 加密
        encrypted = transform_bytes(data, encrypt=True)

        # 写入文件
        with open(output_path, 'wb') as f:
            f.write(encrypted)

        print(f"加密成功!")
        print(f"  输入: {input_path} ({len(data)} 字节)")
        print(f"  输出: {output_path} ({len(encrypted)} 字节)")
        return True

    except Exception as e:
        print(f"加密失败: {e}")
        return False

def decrypt_file(input_path, output_path=None):
    """解密文件"""
    if not os.path.exists(input_path):
        print(f"错误: 文件不存在 - {input_path}")
        return False

    # 默认输出文件名: 将 .aism 替换为 .onnx
    if output_path is None:
        base, ext = os.path.splitext(input_path)
        output_path = base + ".onnx"

    try:
        # 读取文件
        with open(input_path, 'rb') as f:
            data = f.read()

        # 解密
        decrypted = transform_bytes(data, encrypt=False)

        # 写入文件
        with open(output_path, 'wb') as f:
            f.write(decrypted)

        print(f"解密成功!")
        print(f"  输入: {input_path} ({len(data)} 字节)")
        print(f"  输出: {output_path} ({len(decrypted)} 字节)")
        return True

    except Exception as e:
        print(f"解密失败: {e}")
        return False

def main():
    if len(sys.argv) < 2:
        print("AisenX 模型加密/解密工具")
        print()
        print("用法:")
        print("  加密: python encrypt_model.py <input.onnx> [output.aism]")
        print("  解密: python encrypt_model.py <input.aism> [output.onnx]")
        print()
        print("示例:")
        print("  python encrypt_model.py Box.onnx")
        print("  python encrypt_model.py Box.onnx Box_encrypted.aism")
        print("  python encrypt_model.py Box.aism Box_decrypted.onnx")
        return

    input_path = sys.argv[1]
    output_path = sys.argv[2] if len(sys.argv) > 2 else None

    # 根据文件扩展名判断是加密还是解密
    _, ext = os.path.splitext(input_path)
    if ext.lower() == '.onnx':
        encrypt_file(input_path, output_path)
    elif ext.lower() == '.aism':
        decrypt_file(input_path, output_path)
    else:
        print(f"错误: 不支持的文件格式 - {ext}")
        print("支持的格式: .onnx (加密) 或 .aism (解密)")

if __name__ == "__main__":
    main()
