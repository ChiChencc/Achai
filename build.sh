#!/bin/bash
set -e

# ==============================================================================
# 配置部分
# ==============================================================================

# 项目根目录
PROJECT_ROOT=$(pwd)
# 构建目录
BUILD_DIR="build"

# 并行编译核心数
JOBS=$(nproc)

echo "=============================================================================="
echo "开始编译 Achai (x86_64 / 本地)..."
echo "=============================================================================="

# 检查是否为 Debian/Ubuntu 系统
if [ -f "/etc/debian_version" ]; then
    echo "检测到 Debian/Ubuntu 系统，尝试安装构建依赖..."
    # 避免 sudo 交互，如果已经安装则跳过
    sudo apt-get update > /dev/null 2>&1 || true
    sudo apt-get install -y build-essential cmake libssl-dev libcurl4-openssl-dev zlib1g-dev || {
        echo "警告: 依赖安装失败，尝试继续构建..."
    }
fi

# 创建构建目录
mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"

# ==============================================================================
# 运行 CMake
# ==============================================================================
# 注意: 本地编译通常不需要手动编译 zlib/openssl/curl，
# 因为大多数 Linux 发行版已经预装了这些库的开发包 (libcurl4-openssl-dev, libssl-dev, zlib1g-dev)
# 
# 如果你确实需要使用 third_party 下的库进行本地编译 (例如为了保持版本一致)，
# 你可以参考 build_arm.sh 的逻辑，去掉交叉编译相关的 configure 选项。
# 但对于开发和调试，直接使用系统库是最方便的。

echo "[1/2] 配置 CMake..."
cmake -DCMAKE_BUILD_TYPE=Debug \
      -DACHAI_BUILD_TESTS=ON \
      ..

# ==============================================================================
# 编译
# ==============================================================================
echo "[2/2] 编译..."
make -j${JOBS}

echo "=============================================================================="
echo "编译完成!"

# 创建 Achai_run 文件夹
RUN_DIR="${PROJECT_ROOT}/Achai_run"
echo "正在创建运行目录: ${RUN_DIR}..."
mkdir -p "${RUN_DIR}"

# 移动可执行文件
if [ -f "${PROJECT_ROOT}/${BUILD_DIR}/Achai" ]; then
    echo "正在移动可执行文件..."
    cp "${PROJECT_ROOT}/${BUILD_DIR}/Achai" "${RUN_DIR}/"
    chmod +x "${RUN_DIR}/Achai"
else
    echo "错误: 未找到可执行文件 Achai"
    exit 1
fi

# 自动创建 .env 文件 (如果不存在)
ENV_FILE="${RUN_DIR}/.env"
if [ ! -f "${ENV_FILE}" ]; then
    echo "正在生成默认 .env 文件..."
    cat > "${ENV_FILE}" <<EOF
# LLM Configuration
# Default Provider (Optional if using CLI args)
LLM_PROVIDER=volcengine
LLM_MODEL_ID=doubao-1-5-pro-32k-250115

# Provider API Keys
VOLCENGINE_API_KEY=volcengine_api_key_here

# Logger Configuration
ACHAI_LOGGER=2
ACHAI_LOG_TO_CONSOLE=0

# Agent Configuration
ACHAI_MAX_STEPS=10

# Memory Configuration
ACHAI_MEMORY_ARCHIVE_THRESHOLD=25
ACHAI_MEMORY_ARCHIVE_CONTEXT=5

ACHAI_SYSTEM_PROMPT_PATH=./prompt/system_prompt.md

# Chat Configuration
ACHAI_CHAT_HISTORY_LIMIT=10

# Embedding Configuration
ACHAI_EMBEDDING_MODEL=./models/embedding/bge-small-zh-v1.5-f32.gguf

# MQTT Configuration
MQTT_HOST=broker.emqx.io
MQTT_PORT=1883
MQTT_CLIENT_ID=achai_client_local_$(date +%s)  # 自动生成客户端ID
MQTT_TOPIC_IN=achai/chat/in$(date +%s)
MQTT_TOPIC_OUT=achai/chat/out$(date +%s)
# MQTT_USERNAME=your_username
# MQTT_PASSWORD=your_password

# MCP Configuration
EOF
    echo ".env 文件已创建: ${ENV_FILE}"
else
    echo ".env 文件已存在，跳过创建。"
fi

# 复制 prompt 和 models 目录结构 (如果是相对路径引用)
# 这里我们假设用户希望是一个独立的运行包
echo "正在准备运行环境..."
mkdir -p "${RUN_DIR}/prompt"
if [ -f "${PROJECT_ROOT}/prompt/system_prompt.md" ]; then
    cp "${PROJECT_ROOT}/prompt/system_prompt.md" "${RUN_DIR}/prompt/"
fi

mkdir -p "${RUN_DIR}/models/embedding"
# 复制 Embedding 模型 (如果源文件存在且目标文件不存在)
SRC_EMBEDDING="${PROJECT_ROOT}/models/embedding/bge-small-zh-v1.5-f32.gguf"
DST_EMBEDDING="${RUN_DIR}/models/embedding/bge-small-zh-v1.5-f32.gguf"

if [ -f "${SRC_EMBEDDING}" ]; then
    if [ ! -f "${DST_EMBEDDING}" ]; then
        echo "正在复制 Embedding 模型..."
        cp "${SRC_EMBEDDING}" "${DST_EMBEDDING}"
    else
        echo "Embedding 模型已存在，跳过复制。"
    fi
else
    echo "警告: 源 Embedding 模型未找到 (${SRC_EMBEDDING})，请手动下载或放置。"
fi

echo "=============================================================================="
echo "构建与部署完成!"
echo "运行目录: ${RUN_DIR}"
echo "进入目录运行: cd ${RUN_DIR} && ./Achai"
echo "=============================================================================="
