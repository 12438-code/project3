# vGPU-Shim-Mdev 项目

## 项目概述

vGPU-Shim-Mdev 是一个Linux内核驱动项目，实现VFIO-Mdev框架，目标是在不支持SR-IOV的国产GPU硬件上实现软件定义的介导式直通。

## 项目结构

```
vgpu-shim-mdev/
├── README.md                    # 项目说明文档
├── LICENSE                      # 开源许可证
├── Makefile                     # 主构建文件
├── Kconfig                      # 内核配置选项
├── vgpu_shim.symvers           # 符号版本文件
├── Module.supported            # 支持的模块列表
│
├── include/                    # 公共头文件
│   ├── shim_core.h             # 核心数据结构定义
│   ├── hal_interface.h         # HAL接口定义
│   ├── shim_pci.h              # PCI模拟相关定义
│   ├── shim_mmio.h             # MMIO处理相关定义
│   └── shim_registry.h         # 注册管理相关定义
│
├── src/                        # 源代码目录
│   ├── vgpu_shim_main.c       # 主模块文件
│   ├── core/                   # 核心模块
│   │   ├── shim_core.c         # 生命周期管理
│   │   └── Makefile
│   ├── pci/                    # PCI模拟模块
│   │   ├── shim_pci.c          # PCI配置空间模拟
│   │   ├── shim_pci.h
│   │   └── Makefile
│   ├── mmio/                   # MMIO处理模块
│   │   ├── shim_mmio.c         # MMIO拦截实现
│   │   ├── shim_mmio.h
│   │   └── Makefile
│   ├── registry/               # 注册管理模块
│   │   ├── shim_registry.c     # mdev设备注册
│   │   └── Makefile
│   └── hal/                    # 硬件抽象层
│       ├── hal_mock.c          # HAL的Mock实现
│       ├── hal_common.c        # HAL通用功能
│       └── Makefile
```

## 核心模块

### 1. vGPU Registry
- **职责**: 负责 mdev_register_device，管理sysfs节点
- **关键文件**: shim_registry.c
- **接口**: VFIO-Mdev框架接口

### 2. PCI Emulator
- **职责**: 维护虚拟配置空间，处理Guest枚举请求
- **关键文件**: shim_pci.c
- **接口**: PCI配置空间模拟

### 3. MMIO Trap Engine
- **职责**: 拦截Guest对BAR空间的读写
- **关键文件**: shim_mmio.c
- **接口**: MMIO读写回调

### 4. HAL (Hardware Abstraction Layer)
- **职责**: 隔离底层驱动差异
- **关键文件**: hal_interface.h, hal_mock.c
- **接口**: 统一的资源操作接口

## 构建要求

### 系统要求
- Linux内核版本 4.14 或更高
- 支持VFIO和MDEV的内核配置
- GCC编译器
- Make构建工具

### 内核配置选项
确保内核启用了以下配置选项：
```
CONFIG_MDEV=y
CONFIG_VFIO=y
CONFIG_PCI=y
CONFIG_IOMMU_SUPPORT=y
```

## 构建方法

### 1. 基本构建
```bash
make
```

### 2. 调试模式构建
```bash
make debug
```

### 3. Mock模式构建
```bash
make mock
```

### 4. Real模式构建
```bash
make real
```

### 5. 安装模块
```bash
make install
```

### 6. 加载模块
```bash
make load
```

### 7. 卸载模块
```bash
make unload
```

## 模块参数

| 参数 | 类型 | 默认值 | 描述 |
|------|------|--------|------|
| max_vgpu_count | uint | 8 | 最大vGPU实例数(1-32) |
| debug_enabled | bool | false | 启用调试日志 |
| hal_mode | uint | 0 | HAL模式: 0=Mock, 1=Real |
| vendor_id | ushort | 0x10DE | 模拟的PCI厂商ID |
| device_id | ushort | 0x1234 | 模拟的PCI设备ID |

## 使用方法

### 1. 加载模块
```bash
sudo insmod vgpu_shim.ko max_vgpu_count=4 debug_enabled=true
```

### 2. 创建vGPU设备
```bash
echo "vgpu-basic" > /sys/class/mdev_bus/.../mdev_supported_types
echo "vgpu-basic" > /sys/class/mdev_bus/.../create
```

### 3. 查看设备状态
```bash
ls -la /sys/class/mdev_bus/
cat /sys/class/mdev_bus/.../name
cat /sys/class/mdev_bus/.../state
```

## 调试

### 启用调试日志
```bash
# 加载模块时启用调试
sudo insmod vgpu_shim.ko debug_enabled=true

# 或者动态启用
echo 1 > /sys/module/vgpu_shim/parameters/debug_enabled
```

### 查看调试日志
```bash
dmesg | grep "\[VGPU\]"
dmesg | grep "\[REGISTRY\]"
dmesg | grep "\[MAIN\]"
```

## 开发阶段

### Phase 1 (Mock模式)
- 使用Mock HAL实现
- 模拟硬件操作
- 用于开发和测试

### Phase 2 (Real模式)
- 使用真实HAL实现
- 连接实际硬件驱动
- 用于生产环境

## 故障排除

### 常见问题

1. **模块加载失败**
   - 检查内核版本兼容性
   - 确认内核配置选项
   - 查看dmesg错误信息

2. **设备创建失败**
   - 检查权限设置
   - 确认mdev支持
   - 查看sysfs错误

3. **性能问题**
   - 启用性能监控
   - 检查资源使用情况
   - 调整vGPU配置

### 调试命令
```bash
# 检查模块状态
lsmod | grep vgpu_shim
modinfo vgpu_shim

# 检查设备状态
lspci -nnv | grep -i vga
cat /proc/iomem | grep vgpu

# 查看统计信息
cat /sys/class/mdev_bus/.../statistics
```

## 贡献指南

1. Fork项目仓库
2. 创建功能分支
3. 提交代码更改
4. 创建Pull Request

## 许可证

本项目采用GPL v2许可证，详见LICENSE文件。

## 联系方式

- 项目主页: [项目URL]
- 问题报告: [Issue Tracker URL]
- 邮件: [Contact Email]