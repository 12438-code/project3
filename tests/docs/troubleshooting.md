
# VGPU Shim 测试故障排除指南

本文档提供了VGPU Shim测试过程中常见问题的诊断和解决方案。

## 目录

1. [环境问题](#环境问题)
2. [编译问题](#编译问题)
3. [模块加载问题](#模块加载问题)
4. [测试执行问题](#测试执行问题)
5. [性能问题](#性能问题)
6. [调试技巧](#调试技巧)

## 环境问题

### 1. 内核版本不兼容

#### 问题描述
- 编译时出现内核API不兼容错误
- 模块加载时出现版本不匹配警告

#### 诊断方法
```bash
# 检查当前内核版本
uname -r

# 检查内核源码版本
ls /lib/modules/$(uname -r)/build

# 检查内核配置
grep "CONFIG_" /lib/modules/$(uname -r)/build/.config | head -10
```

#### 解决方案
1. **安装匹配的内核开发包**
   ```bash
   # Ubuntu/Debian
   sudo apt-get install linux-headers-$(uname -r)
   
   # CentOS/RHEL
   sudo yum install kernel-devel-$(uname -r)
   ```

2. **使用兼容的内核版本**
   - 推荐使用Linux 4.15+或5.4+
   - 避免使用太新的内核（可能有不兼容的API变更）

3. **更新内核配置**
   ```bash
   # 检查必要的内核选项
   grep CONFIG_MDEV /boot/config-$(uname -r)
   grep CONFIG_VFIO /boot/config-$(uname -r)
   grep CONFIG_PCI /boot/config-$(uname -r)
   ```

### 2. 权限问题

#### 问题描述
- 编译时出现权限拒绝错误
- 模块加载时需要root权限
- 测试脚本执行权限不足

#### 诊断方法
```bash
# 检查当前用户
whoami

# 检查sudo配置
sudo -l

# 检查文件权限
ls -la /dev/kmsg
ls -la /sys/module/
```

#### 解决方案
1. **设置正确的文件权限**
   ```bash
   # 给测试脚本执行权限
   chmod +x tests/scripts/*.sh
   
   # 确保内核模块可读
   chmod 644 *.ko
   ```

2. **配置sudo免密码**
   ```bash
   # 编辑sudoers文件
   sudo visudo
   
   # 添加以下行（替换username）
   username ALL=(ALL) NOPASSWD: /path/to/tests/scripts/*
   ```

3. **使用正确的用户执行**
   ```bash
   # 普通用户执行编译
   make build-tests
   
   # root用户执行模块测试
   sudo make test-integration
   ```

### 3. 依赖缺失

#### 问题描述
- 编译时出现头文件找不到
- 链接时出现未定义符号
- 运行时出现库缺失

#### 诊断方法
```bash
# 检查编译工具
gcc --version
make --version

# 检查内核头文件
ls /lib/modules/$(uname -r)/build/include/

# 检查必要的包
dpkg -l | grep linux-headers
rpm -qa | grep kernel-devel
```

#### 解决方案
1. **安装必要的开发包**
   ```bash
   # Ubuntu/Debian
   sudo apt-get install build-essential linux-headers-$(uname -r)
   
   # CentOS/RHEL
   sudo yum groupinstall "Development Tools"
   sudo yum install kernel-devel-$(uname -r)
   ```

2. **设置正确的包含路径**
   ```bash
   # 检查Makefile中的包含路径
   grep ccflags-y Makefile
   
   # 手动设置环境变量
   export KERNEL_SRC=/lib/modules/$(uname -r)/build
   ```

## 编译问题

### 1. 编译错误

#### 问题描述
- 编译过程中出现语法错误
- 类型不匹配错误
- 未定义的函数或变量

#### 诊断方法
```bash
# 详细编译输出
make V=1

# 检查编译日志
cat build.log | grep error

# 检查警告信息
cat build.log | grep warning
```

#### 常见错误和解决方案

1. **头文件路径错误**
   ```
   error: linux/module.h: No such file or directory
   ```
   **解决方案**:
   ```bash
   # 设置正确的内核源码路径
   export KERNEL_SRC=/lib/modules/$(uname -r)/build
   
   # 或在Makefile中指定
   make KERNEL_SRC=/lib/modules/$(uname -r)/build
   ```

2. **类型不匹配**
   ```
   error: incompatible pointer types
   ```
   **解决方案**:
   - 检查函数参数类型
   - 使用正确的类型转换
   - 更新函数声明

3. **未定义的符号**
   ```
   error: undefined reference to `function_name'
   ```
   **解决方案**:
   - 检查函数是否在正确的源文件中
   - 确保函数被正确导出
   - 检查链接顺序

### 2. 编译警告

#### 问题描述
- 编译过程中出现大量警告
- 可能导致运行时问题

#### 诊断方法
```bash
# 检查警告类型
make 2>&1 | grep -E "warning:|error:" | head -20

# 统计警告数量
make 2>&1 | grep -c "warning:"
```

#### 常见警告和解决方案

1. **未使用的变量**
   ```
   warning: unused variable 'var_name'
   ```
   **解决方案**:
   ```c
   // 使用__attribute__((unused))
   int unused_var __attribute__((unused));
   
   // 或者使用编译器属性
   #pragma GCC diagnostic push
   #pragma GCC diagnostic ignored "-Wunused-variable"
   int unused_var;
   #pragma GCC diagnostic pop
   ```

2. **函数声明不匹配**
   ```
   warning: function declaration isn't a prototype
   ```
   **解决方案**:
   ```c
   // 使用完整的函数原型
   void function_name(int param1, char param2);
   ```

### 3. 链接错误

#### 问题描述
- 链接过程中出现未定义引用
- 多重定义错误
- 库依赖问题

#### 诊断方法
```bash
# 检查链接错误
make 2>&1 | grep "undefined reference"

# 检查符号表
nm vgpu_shim.o | grep function_name

# 检查模块依赖
modinfo vgpu_shim.ko
```

#### 解决方案
1. **导出必要的符号**
   ```c
   // 在源文件中导出符号
   EXPORT_SYMBOL(function_name);
   ```

2. **解决多重定义**
   ```c
   // 使用static限制作用域
   static int local_variable;
   
   // 使用条件编译
   #ifdef CONFIG_FEATURE
   int feature_variable;
   #endif
   ```

## 模块加载问题

### 1. 模块加载失败

#### 问题描述
- insmod命令失败
- 内核拒绝加载模块
- 模块依赖问题

#### 诊断方法
```bash
# 尝试加载模块
sudo insmod vgpu_shim.ko

# 检查内核日志
dmesg | tail -20

# 检查模块状态
lsmod | grep vgpu

# 检查模块信息
modinfo vgpu_shim.ko
```

#### 常见错误和解决方案

1. **版本不匹配**
   ```
   insmod: ERROR: could not insert module: Invalid module format
   ```
   **解决方案**:
   ```bash
   # 重新编译匹配当前内核
   make clean
   make
   
   # 检查内核版本匹配
   modinfo vgpu_shim.ko | grep vermagic
   uname -r
   ```

2. **符号未解析**
   ```
   insmod: ERROR: Unknown symbol in module
   ```
   **解决方案**:
   ```bash
   # 检查依赖模块
   modprobe --show-depends vgpu_shim
   
   # 加载依赖模块
   sudo modprobe dependency_module
   ```

3. **权限不足**
   ```
   insmod: ERROR: could not insert module: Operation not permitted
   ```
   **解决方案**:
   ```bash
   # 使用sudo权限
   sudo insmod vgpu_shim.ko
   
   # 检查安全模块
   sudo dmesg | grep -i security
   ```

### 2. 模块运行时错误

#### 问题描述
- 模块加载后系统崩溃
- 内核oops或panic
- 模块功能异常

#### 诊断方法
```bash
# 检查内核日志
dmesg | tail -50

# 检查系统日志
journalctl -k | tail -20

# 检查模块状态
cat /proc/modules | grep vgpu

# 检查调试信息
cat /sys/kernel/debug/vgpu_shim/* 2>/dev/null || true
```

#### 解决方案
1. **添加调试信息**
   ```c
   // 在关键位置添加调试输出
   pr_debug("Debug: function %s, line %d\n", __func__, __LINE__);
   pr_info("Info: variable value = %d\n", variable);
   ```

2. **检查内存访问**
   ```c
   // 添加边界检查
   if (index >= max_size) {
       pr_err("Error: index out of bounds\n");
       return -EINVAL;
   }
   
   // 添加空指针检查
   if (!ptr) {
       pr_err("Error: null pointer\n");
       return -EFAULT;
   }
   ```

3. **使用内核调试工具**
   ```bash
   # 启用内核调试
   echo 8 > /proc/sys/kernel/printk
   
   # 使用kdb调试
   echo 1 > /proc/sys/kernel/kdb
   
   # 使用ftrace
   echo function > /sys/kernel/debug/tracing/current_tracer
   echo vgpu_shim > /sys/kernel/debug/tracing/set_ftrace_filter
   ```

## 测试执行问题

### 1. 测试脚本失败

#### 问题描述
- 测试脚本执行失败
- 测试用例无法运行
- 测试结果不准确

#### 诊断方法
```bash
# 检查脚本权限
ls -la tests/scripts/*.sh

# 检查脚本语法
bash -n tests/scripts/run_tests.sh

# 详细执行测试
bash -x tests/scripts/run_tests.sh
```

#### 解决方案
1. **修复脚本权限**
   ```bash
   # 添加执行权限
   chmod +x tests/scripts/*.sh
   
   # 检查所有者权限
   sudo chown $USER:$USER tests/scripts/*.sh
   ```

2. **修复脚本路径**
   ```bash
   # 检查脚本中的路径
   grep -n "cd " tests/scripts/run_tests.sh
   
   # 使用绝对路径
   sed -i 's|cd tests|cd /full/path/to/tests|' tests/scripts/run_tests.sh
   ```

3. **修复环境变量**
   ```bash
   # 检查必要的环境变量
   echo $PATH
   echo $KERNEL_SRC
   
   # 设置环境变量
   export PATH=$PATH:/usr/local/bin
   export KERNEL_SRC=/lib/modules/$(uname -r)/build
   ```

### 2. 测试超时

#### 问题描述
- 测试执行时间过长
- 测试脚本超时退出
- 性能测试无法完成

#### 诊断方法
```bash
# 检查系统负载
top
uptime

# 检查内存使用
free -h
cat /proc/meminfo

# 检查磁盘I/O
iostat -x 1
```

#### 解决方案
1. **调整超时设置**
   ```bash
   # 增加测试超时时间
   ./tests/scripts/run_tests.sh --timeout 600
   
   # 或者禁用超时
   ./tests/scripts/run_tests.sh --timeout 0
   ```

2. **优化测试参数**
   ```bash
   # 减少测试迭代次数
   # 在测试代码中修改常量
   #define TEST_ITERATIONS 1000  // 原来可能是10000
   
   # 减少并发线程数
   #define MAX_THREADS 4  // 原来可能是8
   ```

3. **排除系统干扰**
   ```bash
   # 停止不必要的服务
   sudo systemctl stop bluetooth
   sudo systemctl stop cups
   
   # 调整进程优先级
   sudo nice -n -10 ./tests/scripts/run_tests.sh
   ```

### 3. 测试结果异常

#### 问题描述
- 测试结果不符合预期
- 假阳性或假阴性结果
- 测试覆盖率不足

#### 诊断方法
```bash
# 检查测试日志
cat reports/test_report_*.html

# 检查详细输出
./tests/scripts/run_tests.sh --verbose

# 检查内核日志
dmesg | grep -i vgpu
```

#### 解决方案
1. **验证测试环境**
   ```bash
   # 检查测试依赖
   lsmod | grep -E "vfio|mdev|iomm"
   
   # 检查硬件支持
   lspci | grep -i "vga\|display"
   
   # 检查虚拟化支持
   grep -E "vmx|svm" /proc/cpuinfo
   ```

2. **更新测试用例**
   ```c
   // 添加更严格的验证
   TEST_ASSERT_EQ(expected, actual, "Value mismatch: expected %d, got %d", expected, actual);
   
   // 添加边界条件测试
   for (int i = 0; i <= max_size; i++) {
       test_boundary_condition(i);
   }
   ```

3. **增加测试覆盖率**
   ```c
   // 添加错误路径测试
   ret = function_call();
   if (ret != 0) {
       // 测试错误处理路径
       test_error_handling(ret);
   }
   
   // 添加异常情况测试
   test_with_null_parameters();
   test_with_invalid_parameters();
   ```

## 性能问题

### 1. 测试执行缓慢

#### 问题描述
- 测试执行时间过长
- 性能测试结果差
- 系统响应缓慢

#### 诊断方法
```bash
# 检查系统资源
top -p $(pgrep -f test)
htop

# 检查I/O性能
iotop
iostat 1

# 检查内存使用
valgrind --tool=massif ./test_program
```

#### 解决方案
1. **优化测试代码**
   ```c
   // 减少不必要的分配
   static char buffer[BUFFER_SIZE];  // 而不是动态分配
   
   // 使用更高效的算法
   qsort(array, size, sizeof(item), compare_function);
   
   // 减少系统调用
   static int cached_value = -1;
   if (cached_value < 0) {
       cached_value = expensive_system_call();
   }
   ```

2. **调整测试参数**
   ```bash
   # 减少测试数据量
   #define TEST_SIZE 1000  // 而不是10000
   
   # 增加批处理大小
   #define BATCH_SIZE 100
   
   # 减少测试频率
   #define TEST_INTERVAL_MS 100
   ```

3. **使用性能分析工具**
   ```bash
   # 使用perf分析
   perf record -g ./test_program
   perf report
   
   # 使用gprof分析
   gcc -pg test_program.c -o test_program
   ./test_program
   gprof test_program gmon.out
   ```

### 2. 内存使用过高

#### 问题描述
- 测试过程中内存使用持续增长
- 系统出现内存不足
- 可能的内存泄漏

#### 诊断方法
```bash
# 监控内存使用
watch -n 1 'free -h'

# 检查进程内存
ps aux | grep test

# 使用valgrind检测内存泄漏
valgrind --tool=memcheck --leak-check=full ./test_program
```

#### 解决方案
1. **修复内存泄漏**
   ```c
   // 确保每次分配都有对应的释放
   ptr = kmalloc(size, GFP_KERNEL);
   // ... 使用ptr ...
   kfree(ptr);
   
   // 检查错误路径的释放
   if (error) {
       kfree(ptr);
       return error;
   }
   ```

2. **优化内存使用**
   ```c
   // 使用内存池
   struct kmem_cache *cache;
   cache = kmem_cache_create("test_cache", sizeof(struct test_object), 0, 0, NULL);
   
   // 重用内存对象
   obj = kmem_cache_alloc(cache, GFP_KERNEL);
   kmem_cache_free(obj, cache);
   ```

3. **添加内存监控**
   ```c
   // 在关键位置添加内存检查
   pr_debug("Memory usage: allocated=%d, freed=%d\n", 
            allocated_count, freed_count);
   
   // 使用debugfs显示内存统计
   static int memory_stats_show(struct seq_file *m, void *v) {
       seq_printf(m, "Allocated: %d\n", allocated_count);
       return 0;
   }
   ```

## 调试技巧

### 1. 内核调试

#### 启用内核调试
```bash
# 启用内核调试选项
echo 8 > /proc/sys/kernel/printk

# 启用特定调试
echo 'module vgpu_shim +p' > /sys/kernel/debug/dynamic_debug/control

# 查看调试信息
cat /sys/kernel/debug/vgpu_shim/*
```

#### 使用ftrace
```bash
# 启用函数跟踪
echo function > /sys/kernel/debug/tracing/current_tracer
echo vgpu_shim:* > /sys/kernel/debug/tracing/set_ftrace_filter

# 查看跟踪结果
cat /sys/kernel/debug/tracing/trace_pipe
```

#### 使用kprobe
```bash
# 添加kprobe
echo 'p:vgpu_shim_function_name %dx %si' > /sys/kernel/debug/kprobes/events

# 查看kprobe输出
cat /sys/kernel/debug/kprobes/events/enable
```

### 2. 用户空间调试

#### 使用gdb调试内核模块
```bash
# 启动kgdb
echo g > /proc/sysrq-trigger

# 附加到gdb
gdb vmlinux /proc/kcore

# 在gdb中设置断点
break vgpu_shim_function
continue
```

#### 使用strace跟踪系统调用
```bash
# 跟踪测试脚本
strace -f -o trace.log ./tests/scripts/run_tests.sh

# 跟踪模块加载
strace -f -o load.log sudo insmod vgpu_shim.ko
```

### 3. 日志分析

#### 内核日志分析
```bash
# 过滤相关日志
dmesg | grep -i vgpu

# 实时监控日志
dmesg -w | grep -i vgpu

# 分析错误模式
dmesg | grep -i "error\|fail\|bug" | grep vgpu
```

#### 测试日志分析
```bash
# 解析测试结果
grep -E "PASS|FAIL" reports/test_report_*.txt

# 统计测试结果
grep -c "PASS" reports/test_report_*.txt
grep -c "FAIL" reports/test_report_*.txt

# 查找超时测试
grep -i timeout reports/test_report_*.txt
```

## 常见问题FAQ

### Q1: 编译时出现"linux/module.h: No such file or directory"
**A**: 这是内核头文件路径问题，解决方案：
```bash
export KERNEL_SRC=/lib/modules/$(uname -r)/build
make KERNEL_SRC=$KERNEL_SRC
```

### Q2: 模块加载时出现"Invalid module format"
**A**: 这是内核版本不匹配问题，解决方案：
```bash
make clean
make
modinfo vgpu_shim.ko | grep vermagic
```

### Q3: 测试脚本需要root权限但不想使用sudo
**A**: 可以配置免密