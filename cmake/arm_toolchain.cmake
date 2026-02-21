# 目标系统
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

# 交叉编译器路径 (请确保已安装 gcc-aarch64-linux-gnu)
set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)

# 查找库的根路径 (Sysroot)
# 注意: CMAKE_PREFIX_PATH 传入的路径会自动被 CMake 处理，但为了保险起见，
# 我们也可以将其加入到 FIND_ROOT_PATH 中 (如果从命令行传入)
set(CMAKE_FIND_ROOT_PATH 
    /usr/aarch64-linux-gnu 
    ${CMAKE_PREFIX_PATH}
)

# 调整查找行为：只在目标环境中查找库和头文件
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
