# VGPU Shim 测试框架

本文档介绍了VGPU Shim项目的测试框架，包括测试类型、使用方法和最佳实践。

## 目录结构

```
tests/
├── README.md                    # 本文档
├── test_framework.h             # 测试框架头文件
├── test_utils.c                 # 测试工具函数
├── unit/                       # 单元测试
│   ├── hal_mock_test.c         # HAL接口测试
│   ├── pci_test.c             # PCI配置空间测试
│   ├── core_test.c            # 核心功能测试
│   ├── mmio_test.c            # MMIO拦截测试
│   └── Makefile              # 单元测试构建文件
├── integration/                # 集成测试
│   ├── integration_test.c      # 集成测试模块
│   └── Makefile              # 集成测试构建文件
├── performance/                 # 性能测试
│   ├── performance_test.c     # 性能测试模块
│   ├── stress_test.c          # 压力测试模块
│   └── Makefile              # 性能测试构建文件
├── scripts/                    # 测试脚本
│   ├── run_tests.sh          # 主测试执行脚本
│   ├── validate_build.sh     # 构建验证脚本
│   ├── validate_load.sh      # 模块加载验证脚本
│   └── validate_functionality.sh # 功能验证脚本
└── docs/                       # 测试文档
    ├── test_cases.md         # 测试用例文档
    └── troubleshooting.md  # 故障排除指南
```

## 测试类型

### 1. 单元测试 (Unit Tests)

单元测试针对各个模块的独立功能进行测试，确保每个组件按预期工作。

#### 测试模块

- **HAL接口测试** (`hal_mock_test.c`)
  - 测试HAL Mock接口的初始化、清理和基本操作
  - 验证vGPU创建、销毁、MMIO映射等功能
  - 测试错误处理和并发操作

- **PCI配置空间测试** (`pci_test.c`)
  - 测试PCI配置空间的读写操作
  - 验证BAR配置、能力配置、中断配置
  - 测试配置空间验证和保存/恢复

- **核心功能测试** (`core_test.c`)
  - 测试核心模块的初始化、状态管理
  - 验证vGPU生命周期管理
  - 测试配置更新和统计信息

- **MMIO拦截测试** (`mmio_test.c`)
  - 测试MMIO读写拦截功能
  - 验证访问日志和区域管理
  - 测试性能统计和访问限制

### 2. 集成测试 (Integration Tests)

集成测试验证各模块之间的协作和端到端功能。

#### 测试场景

- **模块加载/卸载测试**
  - 验证模块可以正确加载和卸载
  - 检查加载过程中的错误处理

- **端到端vGPU创建流程**
  - 测试从HAL初始化到vGPU创建的完整流程
  - 验证各组件间的数据传递

- **MMIO拦截集成**
  - 测试MMIO拦截在各层级的正确传递
  - 验证HAL和MMIO模块的协作

- **多vGPU并发操作**
  - 测试同时创建和管理多个vGPU
  - 验证并发访问的正确性

### 3. 性能测试 (Performance Tests)

性能测试评估系统在各种负载下的性能表现。

#### 测试指标

- **MMIO访问性能**
  - 测量MMIO读写操作的延迟和吞吐量
  - 验证性能满足实时要求

- **vGPU操作性能**
  - 测量vGPU创建、查找、销毁的性能
  - 确保操作在可接受的时间范围内

- **并发性能**
  - 测试多线程环境下的性能表现
  - 验证系统在高并发下的稳定性

### 4. 压力测试 (Stress Tests)

压力测试验证系统在极限条件下的稳定性和可靠性。

#### 测试场景

- **高负载MMIO访问**
  - 模拟大量并发MMIO访问
  - 验证系统不会崩溃或内存泄漏

- **内存分配压力**
  - 测试频繁的内存分配和释放
  - 验证内存管理的正确性

- **长时间运行测试**
  - 持续运行测试以检测内存泄漏
  - 验证系统长期稳定性

## 使用方法

### 快速开始

1. **构建所有测试**
   ```bash
   make build-tests
   ```

2. **运行所有测试**
   ```bash
   make test
   # 或者
   ./tests/scripts/run_tests.sh
   ```

3. **运行特定类型的测试**
   ```bash
   # 单元测试
   make test-unit
   # 集成测试
   make test-integration
   # 性能测试
   make test-performance
   # 压力测试
   make test-stress
   ```

### 详细使用

#### 运行测试脚本

测试执行脚本 `run_tests.sh` 提供了丰富的选项：

```bash
# 基本用法
./tests/scripts/run_tests.sh [测试类型] [选项]

# 示例
./tests/scripts/run_tests.sh all                    # 运行所有测试
./tests/scripts/run_tests.sh unit --verbose        # 详细运行单元测试
./tests/scripts/run_tests.sh --clean performance  # 清理后运行性能测试
./tests/scripts/run_tests.sh --report all        # 生成报告
```

#### 选项说明

- `-h, --help`: 显示帮助信息
- `-v, --verbose`: 详细输出
- `-q, --quiet`: 静默模式
- `-c, --clean`: 测试前清理
- `-r, --report`: 生成详细报告
- `-f, --force`: 强制运行所有测试
- `--no-build`: 跳过构建步骤
- `--no-load`: 跳过模块加载测试
- `--timeout`: 设置测试超时时间

#### 验证脚本

验证脚本用于检查Phase 1验收标准：

```bash
# 构建验证
./tests/scripts/validate_build.sh

# 模块加载验证（需要root权限）
sudo ./tests/scripts/validate_load.sh

# 功能验证（需要root权限）
sudo ./tests/scripts/validate_functionality.sh

# 运行所有验证
make validate-all
```

### Makefile目标

项目根目录的Makefile提供了以下测试相关目标：

#### 构建目标
- `make build-tests`: 构建所有测试模块
- `make clean-tests`: 清理测试文件

#### 测试目标
- `make test`: 运行所有测试
- `make test-unit`: 运行单元测试
- `make test-integration`: 运行集成测试
- `make test-performance`: 运行性能测试
- `make test-stress`: 运行压力测试
- `make test-validate`: 运行验证脚本

#### 验证目标
- `make validate-build`: 验证构建
- `make validate-load`: 验证模块加载
- `make validate-functionality`: 验证功能
- `make validate-all`: 运行所有验证

#### 高级目标
- `make ci`: 持续集成测试
- `make coverage`: 生成测试覆盖率报告
- `make benchmark`: 运行性能基准测试
- `make regression`: 运行回归测试

## Phase 1验收标准

测试框架专门设计用于验证Phase 1验收标准：

### 1. 编译通过
- **目标**: 模块 `gpu_shim.ko` 加载无报错
- **验证**: `validate_build.sh` 脚本检查编译过程
- **测试**: 单元测试确保所有组件正确编译

### 2. 设备创建
- **目标**: dmesg 显示 `[MOCK] Creating Context...`
- **验证**: `validate_load.sh` 脚本检查内核日志
- **测试**: 集成测试验证设备创建流程

### 3. Guest识别
- **目标**: QEMU启动Guest后，lspci -v 能看到显卡设备，Vendor ID正确
- **验证**: `validate_functionality.sh` 脚本检查PCI设备识别
- **测试**: 集成测试模拟Guest环境

### 4. 控制流打通
- **目标**: Guest加载原厂驱动时，Host端dmesg疯狂滚动`[TRAP] Guest read BAR0 offset...`日志
- **验证**: `validate_functionality.sh` 脚本检查MMIO拦截日志
- **测试**: MMIO测试验证拦截功能

## 测试报告

### 报告生成

测试框架会自动生成多种类型的报告：

1. **构建报告** (`build_report_*.txt`)
   - 编译结果统计
   - 警告和错误信息
   - 编译产物清单

2. **加载报告** (`load_report_*.txt`)
   - 模块加载状态
   - 系统稳定性检查
   - 内核日志摘要

3. **功能报告** (`functionality_report_*.txt`)
   - 功能验证结果
   - 设备识别状态
   - 性能监控数据

4. **HTML报告** (`test_report_*.html`)
   - 综合测试结果
   - 图表和统计
   - 日志文件链接

### 报告位置

所有报告都保存在 `reports/` 目录下，按时间戳命名：

```bash
ls reports/
build_report_20231217_143022.txt
load_report_20231217_143045.txt
functionality_report_20231217_143108.txt
test_report_20231217_143130.html
```

## 最佳实践

### 1. 测试环境准备

- 使用干净的测试环境
- 确保内核版本兼容性
- 准备必要的测试工具

### 2. 测试执行

- 按顺序执行：构建 → 单元测试 → 集成测试 → 性能测试
- 检查每个阶段的输出
- 保存测试日志用于分析

### 3. 结果分析

- 关注失败测试的详细日志
- 分析性能指标是否符合预期
- 检查系统稳定性指标

### 4. 持续集成

- 在代码提交前运行完整测试
- 设置自动化测试流水线
- 定期运行回归测试

## 故障排除

常见问题和解决方案请参考：
- [测试用例文档](docs/test_cases.md)
- [故障排除指南](docs/troubleshooting.md)

## 贡献指南

### 添加新测试

1. 在相应的测试文件中添加测试用例
2. 更新测试用例文档
3. 确保测试遵循框架规范
4. 运行完整测试套件验证

### 测试规范

- 使用统一的测试函数命名
- 添加适当的错误处理
- 包含详细的测试日志
- 确保测试的可重复性

## 联系方式

如有问题或建议，请通过以下方式联系：
- 项目Issue系统
- 开发团队邮件列表
- 技术讨论论坛

---

*最后更新: 2023年12月17日*