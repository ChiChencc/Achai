# 编译器设置
CC_LOCAL = gcc
CC_CROSS = aarch64-linux-gnu-gcc

# 编译选项
CFLAGS = -I./src -Wall -Wextra -O2
# LDFLAGS = -lcurl # 由于已改用 CLI 调用，暂时移除链接库

# 目标文件
TARGET = Achai
TARGET_CROSS = $(TARGET)_arm64

# 源文件列表
SRCS = src/main.c \
       src/network/llm_client.c \
       src/network/model_driver/model_driver_volcengine.c \
       src/utils/cJSON.c \
       src/core/context.c \
       src/core/agent.c \
       src/core/scheduler.c \
       src/utils/logger.c \
       src/skill/skills.c \
       src/tools/registry.c \
       src/tools/tool_list.c \
       src/tools/definitions/run_shell.c \
       src/tools/definitions/timer.c

OBJS = $(SRCS:.c=.o)

# 默认目标：打印帮助
.PHONY: all help local cross clean deploy

all: help

help:
	@echo "Available targets:"
	@echo "  make local   - Build for current host (WSL/x86)"
	@echo "  make cross   - Cross-compile for Raspberry Pi (ARM64)"
	@echo "  make clean   - Remove build artifacts"
	@echo "  make deploy  - Build cross and scp to Raspberry Pi (requires HOST/USER setup)"

# 本地编译 (x86/WSL)
local: $(SRCS)
	@echo "Building for LOCAL host..."
	$(CC_LOCAL) $(CFLAGS) -o $(TARGET) $(SRCS)
	@echo "Build complete: ./$(TARGET)"

# 交叉编译 (ARM64/Raspberry Pi)
cross: $(SRCS)
	@echo "Building for ARM64 target..."
	@if command -v $(CC_CROSS) >/dev/null 2>&1; then \
		$(CC_CROSS) $(CFLAGS) -o $(TARGET_CROSS) $(SRCS); \
		echo "Build complete: ./$(TARGET_CROSS)"; \
		echo "Check arch: $$(file $(TARGET_CROSS))"; \
	else \
		echo "Error: Cross-compiler '$(CC_CROSS)' not found."; \
		echo "Install with: sudo apt-get install gcc-aarch64-linux-gnu"; \
		exit 1; \
	fi

# 清理
clean:
	rm -f $(TARGET) $(TARGET_CROSS) *.o

# 部署 (可选)
# 使用示例: make deploy PI_HOST=192.168.1.100 PI_USER=pi
deploy: cross
	@test -n "$(PI_HOST)" || (echo "Error: PI_HOST not set"; exit 1)
	@test -n "$(PI_USER)" || (echo "Error: PI_USER not set"; exit 1)
	@echo "Deploying to $(PI_USER)@$(PI_HOST)..."
	scp $(TARGET_CROSS) $(PI_USER)@$(PI_HOST):~/
	@echo "Deployed successfully."
