#!/bin/bash
set -e

# ==============================================================================
# 配置部分 (请根据实际情况修改)
# ==============================================================================

# 交叉编译器前缀
CROSS_COMPILE="aarch64-linux-gnu-"
export CC="${CROSS_COMPILE}gcc"
export CXX="${CROSS_COMPILE}g++"
export AR="${CROSS_COMPILE}ar"
export RANLIB="${CROSS_COMPILE}ranlib"

# 项目根目录
PROJECT_ROOT=$(pwd)
# 依赖源码目录
THIRD_PARTY_DIR="${PROJECT_ROOT}/third_party"
# 编译安装目录 (所有的库都会安装到这里，方便最后链接)
INSTALL_DIR="${PROJECT_ROOT}/build_arm_deps"

# 并行编译核心数
JOBS=$(nproc)

echo "=============================================================================="
echo "开始交叉编译依赖库..."
echo "安装目录: ${INSTALL_DIR}"
echo "编译器: ${CC}"
echo "=============================================================================="

# 创建安装目录
mkdir -p "${INSTALL_DIR}"

# ==============================================================================
# 1. 编译 zlib
# ==============================================================================
# 自动检测目录名 (可能是 zlib-1.3.1 或其他版本)
ZLIB_SRC_DIR=$(find "${THIRD_PARTY_DIR}/zlib" -maxdepth 1 -name "zlib-*" -type d | head -n 1)

if [ -n "${ZLIB_SRC_DIR}" ] && [ -d "${ZLIB_SRC_DIR}" ]; then
    echo "[1/4] 正在编译 zlib (源码: $(basename ${ZLIB_SRC_DIR}))..."
    cd "${ZLIB_SRC_DIR}"
    
    # 清理旧构建
    make distclean > /dev/null 2>&1 || true
    
    # 配置
    ./configure --prefix="${INSTALL_DIR}" --static
    
    # 编译安装
    make -j${JOBS}
    make install
    
    echo "zlib 编译完成"
else
    echo "错误: 未找到 zlib 源码目录 (请检查 ${THIRD_PARTY_DIR}/zlib 下是否有 zlib-x.x.x 文件夹)"
    exit 1
fi

# ==============================================================================
# 2. 编译 OpenSSL
# ==============================================================================
# 自动检测目录名
OPENSSL_SRC_DIR=$(find "${THIRD_PARTY_DIR}/openssl" -maxdepth 1 -name "openssl-*" -type d | head -n 1)

if [ -n "${OPENSSL_SRC_DIR}" ] && [ -d "${OPENSSL_SRC_DIR}" ]; then
    echo "[2/4] 正在编译 OpenSSL (源码: $(basename ${OPENSSL_SRC_DIR}))..."
    cd "${OPENSSL_SRC_DIR}"
    
    # 清理旧构建
    make distclean > /dev/null 2>&1 || true
    
    # 配置
    ./Configure linux-aarch64 \
        --prefix="${INSTALL_DIR}" \
        --openssldir="${INSTALL_DIR}/ssl" \
        no-shared no-async no-tests
    
    # 编译安装
    make -j${JOBS}
    make install_sw
    
    echo "OpenSSL 编译完成"
else
    echo "错误: 未找到 OpenSSL 源码目录 (请检查 ${THIRD_PARTY_DIR}/openssl 下是否有 openssl-x.x.x 文件夹)"
    exit 1
fi

# ==============================================================================
# 3. 编译 curl
# ==============================================================================
# 自动检测目录名
CURL_SRC_DIR=$(find "${THIRD_PARTY_DIR}/curl" -maxdepth 1 -name "curl-*" -type d | head -n 1)

if [ -n "${CURL_SRC_DIR}" ] && [ -d "${CURL_SRC_DIR}" ]; then
    echo "[3/4] 正在编译 curl (源码: $(basename ${CURL_SRC_DIR}))..."
    cd "${CURL_SRC_DIR}"
    
    # 清理旧构建
    make distclean > /dev/null 2>&1 || true
    
    # 配置
    ./configure --host=aarch64-linux-gnu \
        --prefix="${INSTALL_DIR}" \
        --disable-shared \
        --enable-static \
        --with-openssl="${INSTALL_DIR}" \
        --with-zlib="${INSTALL_DIR}" \
        --without-zstd \
        --disable-ntlm-wb \
        --disable-ntlm \
        --disable-dict --disable-file --disable-ftp --disable-gopher --disable-imap \
        --disable-ldap --disable-ldaps --disable-pop3 --disable-rtsp --disable-smb \
        --disable-smtp --disable-telnet --disable-tftp \
        --without-libpsl --without-libidn2 --without-nghttp2 \
        --disable-threaded-resolver
    
    # 编译安装
    make -j${JOBS}
    make install
    
    echo "curl 编译完成"
else
    echo "错误: 未找到 curl 源码目录 (请检查 ${THIRD_PARTY_DIR}/curl 下是否有 curl-x.x.x 文件夹)"
    exit 1
fi

# ==============================================================================
# 4. 编译 Achai 主项目
# ==============================================================================
echo "[4/4] 正在编译 Achai..."
cd "${PROJECT_ROOT}"

# 创建构建目录
BUILD_DIR="build_arm"
mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"

# 运行 CMake
# -DCMAKE_TOOLCHAIN_FILE: 指定工具链文件
# -DCMAKE_PREFIX_PATH: 告诉 CMake 在哪里查找我们的本地库
cmake -DCMAKE_TOOLCHAIN_FILE=../cmake/arm_toolchain.cmake \
      -DCMAKE_PREFIX_PATH="${INSTALL_DIR}" \
      -DCMAKE_BUILD_TYPE=Release \
      ..

# 编译
make -j${JOBS}

echo "=============================================================================="
echo "编译全部完成!"
echo "可执行文件: ${PROJECT_ROOT}/${BUILD_DIR}/Achai"
echo "请将以下文件复制到 ARM 设备运行:"
echo "1. 可执行文件: Achai"
echo "2. CA 证书: cacert.pem (并设置 export CURL_CA_BUNDLE=/path/to/cacert.pem)"
echo "3. .env 配置文件"
echo "4. skills/ 目录 (如果需要)"
echo "=============================================================================="
