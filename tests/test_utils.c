// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU Shim测试框架工具函数实现
 * 
 * 提供通用的测试工具函数和辅助功能
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/delay.h>
#include <linux/random.h>
#include <linux/ktime.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/pci.h>
#include <linux/io.h>
#include <linux/kmod.h>
#include <linux/string.h>
#include <asm/io.h>

#include "../include/hal_interface.h"
#include "../include/shim_core.h"
#include "test_framework.h"

/* 测试统计信息初始化 */
void test_stats_init(struct test_stats *stats)
{
	if (!stats)
		return;
	
	memset(stats, 0, sizeof(*stats));
	stats->start_time = ktime_get();
}

/* 更新测试统计信息 */
void test_stats_update(struct test_stats *stats, enum test_result result)
{
	if (!stats)
		return;
	
	stats->total++;
	
	switch (result) {
	case TEST_PASS:
		stats->passed++;
		break;
	case TEST_FAIL:
		stats->failed++;
		break;
	case TEST_SKIP:
		stats->skipped++;
		break;
	case TEST_ERROR:
		stats->errors++;
		break;
	}
}

/* 打印测试统计信息 */
void test_stats_print(const struct test_stats *stats)
{
	if (!stats)
		return;
	
	stats->end_time = ktime_get();
	
	pr_info("========== 测试统计信息 ==========\n");
	pr_info("总测试数: %u\n", stats->total);
	pr_info("通过: %u\n", stats->passed);
	pr_info("失败: %u\n", stats->failed);
	pr_info("跳过: %u\n", stats->skipped);
	pr_info("错误: %u\n", stats->errors);
	pr_info("执行时间: %lld ns\n", 
		ktime_to_ns(ktime_sub(stats->end_time, stats->start_time)));
	
	if (stats->total > 0) {
		unsigned int success_rate = (stats->passed * 100) / stats->total;
		pr_info("成功率: %u%%\n", success_rate);
	}
	pr_info("==================================\n");
}

/* 运行单个测试用例 */
enum test_result test_case_run(const struct test_case *test_case)
{
	enum test_result result = TEST_ERROR;
	
	if (!test_case || !test_case->test_func) {
		TEST_ERROR("无效的测试用例");
		return TEST_ERROR;
	}
	
	pr_info("运行测试用例: %s - %s\n", 
		test_case->name, test_case->description);
	
	/* 执行setup函数 */
	if (test_case->setup) {
		test_case->setup();
	}
	
	/* 执行测试函数 */
	result = test_case->test_func();
	
	/* 执行teardown函数 */
	if (test_case->teardown) {
		test_case->teardown();
	}
	
	/* 打印测试结果 */
	switch (result) {
	case TEST_PASS:
		pr_info("✓ %s: 通过\n", test_case->name);
		break;
	case TEST_FAIL:
		pr_err("✗ %s: 失败\n", test_case->name);
		break;
	case TEST_SKIP:
		pr_warn("- %s: 跳过\n", test_case->name);
		break;
	case TEST_ERROR:
		pr_err("✗ %s: 错误\n", test_case->name);
		break;
	}
	
	return result;
}

/* 运行测试套件 */
enum test_result test_suite_run(struct test_suite *suite)
{
	enum test_result result;
	unsigned int i;
	
	if (!suite || !suite->test_cases) {
		TEST_ERROR("无效的测试套件");
		return TEST_ERROR;
	}
	
	pr_info("========== 开始测试套件: %s ==========\n", suite->name);
	
	test_stats_init(&suite->stats);
	
	/* 运行所有测试用例 */
	for (i = 0; i < suite->num_cases; i++) {
		result = test_case_run(&suite->test_cases[i]);
		test_stats_update(&suite->stats, result);
	}
	
	/* 打印统计信息 */
	test_stats_print(&suite->stats);
	
	/* 确定套件结果 */
	if (suite->stats.failed > 0 || suite->stats.errors > 0) {
		return TEST_FAIL;
	} else if (suite->stats.total == suite->stats.skipped) {
		return TEST_SKIP;
	}
	
	return TEST_PASS;
}

/* 内存分配函数 */
void *test_alloc(size_t size)
{
	void *ptr = kmalloc(size, GFP_KERNEL);
	if (!ptr) {
		TEST_ERROR("内存分配失败: %zu bytes", size);
		return NULL;
	}
	return ptr;
}

void test_free(const void *ptr)
{
	kfree(ptr);
}

void *test_alloc_zero(size_t size)
{
	void *ptr = kzalloc(size, GFP_KERNEL);
	if (!ptr) {
		TEST_ERROR("零初始化内存分配失败: %zu bytes", size);
		return NULL;
	}
	return ptr;
}

void *test_alloc_random(size_t size)
{
	void *ptr = test_alloc(size);
	unsigned int i;
	u8 *bytes;
	
	if (!ptr)
		return NULL;
	
	/* 填充随机数据 */
	bytes = (u8 *)ptr;
	for (i = 0; i < size; i++) {
		bytes[i] = (u8)get_random_u32();
	}
	
	return ptr;
}

/* 性能测试函数 */
ktime_t test_measure_time(void (*func)(void))
{
	ktime_t start_time, end_time;
	
	if (!func) {
		TEST_ERROR("无效的函数指针");
		return ktime_set(0, 0);
	}
	
	start_time = ktime_get();
	func();
	end_time = ktime_get();
	
	return ktime_sub(end_time, start_time);
}

/* 延迟函数 */
void test_delay_ms(unsigned int ms)
{
	msleep(ms);
}

void test_delay_us(unsigned int us)
{
	usleep_range(us, us + 10);
}

/* 随机数生成 */
unsigned int test_random_uint(unsigned int min, unsigned int max)
{
	if (min >= max)
		return min;
	
	return min + (get_random_u32() % (max - min + 1));
}

unsigned long test_random_ulong(unsigned long min, unsigned long max)
{
	if (min >= max)
		return min;
	
	return min + (get_random_long() % (max - min + 1));
}

/* 内核模块测试辅助函数 */
int test_load_module(const char *module_name)
{
	char *argv[] = {"/sbin/modprobe", (char *)module_name, NULL};
	char *envp[] = {"HOME=/", "TERM=linux", "PATH=/sbin:/usr/sbin:/bin:/usr/bin", NULL};
	
	if (!module_name) {
		TEST_ERROR("无效的模块名称");
		return -EINVAL;
	}
	
	return call_usermodehelper(argv[0], argv, envp, UMH_WAIT_PROC);
}

int test_unload_module(const char *module_name)
{
	char *argv[] = {"/sbin/rmmod", (char *)module_name, NULL};
	char *envp[] = {"HOME=/", "TERM=linux", "PATH=/sbin:/usr/sbin:/bin:/usr/bin", NULL};
	
	if (!module_name) {
		TEST_ERROR("无效的模块名称");
		return -EINVAL;
	}
	
	return call_usermodehelper(argv[0], argv, envp, UMH_WAIT_PROC);
}

bool test_module_loaded(const char *module_name)
{
	struct module *mod;
	bool found = false;
	
	if (!module_name) {
		TEST_ERROR("无效的模块名称");
		return false;
	}
	
	/* 遍历模块列表 */
	mutex_lock(&module_mutex);
	list_for_each_entry(mod, &modules, list) {
		if (strcmp(mod->name, module_name) == 0) {
			found = true;
			break;
		}
	}
	mutex_unlock(&module_mutex);
	
	return found;
}

/* 文件系统测试辅助函数 */
bool test_file_exists(const char *path)
{
	struct file *file;
	bool exists = false;
	
	if (!path) {
		TEST_ERROR("无效的文件路径");
		return false;
	}
	
	file = filp_open(path, O_RDONLY, 0);
	if (!IS_ERR(file)) {
		exists = true;
		filp_close(file, NULL);
	}
	
	return exists;
}

ssize_t test_file_size(const char *path)
{
	struct file *file;
	struct kstat stat;
	ssize_t size = -1;
	int ret;
	
	if (!path) {
		TEST_ERROR("无效的文件路径");
		return -1;
	}
	
	file = filp_open(path, O_RDONLY, 0);
	if (IS_ERR(file)) {
		TEST_ERROR("无法打开文件: %s", path);
		return -1;
	}
	
	ret = vfs_getattr(&file->f_path, &stat, STATX_SIZE, AT_STATX_SYNC_AS_STAT);
	if (ret == 0) {
		size = stat.size;
	}
	
	filp_close(file, NULL);
	return size;
}

int test_read_file(const char *path, void *buffer, size_t size)
{
	struct file *file;
	loff_t pos = 0;
	ssize_t bytes_read;
	
	if (!path || !buffer) {
		TEST_ERROR("无效的参数");
		return -EINVAL;
	}
	
	file = filp_open(path, O_RDONLY, 0);
	if (IS_ERR(file)) {
		TEST_ERROR("无法打开文件: %s", path);
		return PTR_ERR(file);
	}
	
	bytes_read = kernel_read(file, buffer, size, &pos);
	filp_close(file, NULL);
	
	return bytes_read;
}

int test_write_file(const char *path, const void *buffer, size_t size)
{
	struct file *file;
	loff_t pos = 0;
	ssize_t bytes_written;
	
	if (!path || !buffer) {
		TEST_ERROR("无效的参数");
		return -EINVAL;
	}
	
	file = filp_open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (IS_ERR(file)) {
		TEST_ERROR("无法打开文件: %s", path);
		return PTR_ERR(file);
	}
	
	bytes_written = kernel_write(file, buffer, size, &pos);
	filp_close(file, NULL);
	
	return bytes_written;
}

/* PCI设备测试辅助函数 */
bool test_pci_device_exists(u16 vendor_id, u16 device_id)
{
	struct pci_dev *dev = NULL;
	bool found = false;
	
	/* 遍历PCI设备列表 */
	for_each_pci_dev(dev) {
		if (dev->vendor == vendor_id && dev->device == device_id) {
			found = true;
			break;
		}
	}
	
	return found;
}

int test_pci_read_config(u16 vendor_id, u16 device_id, int offset, u32 *value)
{
	struct pci_dev *dev = NULL;
	int ret = -ENODEV;
	
	if (!value) {
		TEST_ERROR("无效的值指针");
		return -EINVAL;
	}
	
	/* 查找PCI设备 */
	for_each_pci_dev(dev) {
		if (dev->vendor == vendor_id && dev->device == device_id) {
			ret = pci_read_config_dword(dev, offset, value);
			break;
		}
	}
	
	return ret;
}

/* 内存映射I/O测试辅助函数 */
void __iomem *test_ioremap(phys_addr_t phys_addr, size_t size)
{
	return ioremap(phys_addr, size);
}

void test_iounmap(void __iomem *addr)
{
	if (addr)
		iounmap(addr);
}

u32 test_ioread32(const void __iomem *addr)
{
	return ioread32(addr);
}

void test_iowrite32(u32 value, void __iomem *addr)
{
	iowrite32(value, addr);
}

/* 测试数据生成函数 */
void test_generate_pci_config_space(u32 *config_space, size_t size)
{
	u32 vendor_device_id = 0x1234ABCD; /* 示例厂商/设备ID */
	u32 command = 0x00000000; /* 命令寄存器 */
	u32 status = 0x00100000; /* 状态寄存器 */
	u32 class_code = 0x03000000; /* 类代码 */
	u32 header_type = 0x00000000; /* 头类型 */
	size_t i;
	
	if (!config_space || size < 64) {
		TEST_ERROR("无效的配置空间缓冲区");
		return;
	}
	
	/* 初始化为0 */
	memset(config_space, 0, size);
	
	/* 填充基本配置空间 */
	config_space[0] = vendor_device_id;
	config_space[1] = command | (status << 16);
	config_space[2] = class_code | (header_type << 24);
	
	/* 填充BAR */
	for (i = 4; i < 10 && i * 4 < size; i++) {
		config_space[i] = 0x00000000; /* 未映射 */
	}
	
	/* 扩展ROM */
	if (12 * 4 < size) {
		config_space[12] = 0x00000000;
	}
}

/* 模拟MMIO访问模式 */
void test_generate_mmio_pattern(u32 *mmio_data, size_t size)
{
	size_t i;
	
	if (!mmio_data || size == 0) {
		TEST_ERROR("无效的MMIO数据缓冲区");
		return;
	}
	
	/* 生成常见的MMIO访问模式 */
	for (i = 0; i < size / sizeof(u32); i++) {
		switch (i % 8) {
		case 0: /* 寄存器读取 */
			mmio_data[i] = 0x00000001;
			break;
		case 1: /* 状态查询 */
			mmio_data[i] = 0x00000000;
			break;
		case 2: /* 控制寄存器 */
			mmio_data[i] = 0x00000002;
			break;
		case 3: /* 中断状态 */
			mmio_data[i] = 0x00000000;
			break;
		case 4: /* FIFO状态 */
			mmio_data[i] = 0x00000010;
			break;
		case 5: /* 内存配置 */
			mmio_data[i] = 0x12345678;
			break;
		case 6: /* 版本信息 */
			mmio_data[i] = 0x00000100;
			break;
		case 7: /* 能力指针 */
			mmio_data[i] = 0x00000040;
			break;
		}
	}
}

/* 导出符号 */
EXPORT_SYMBOL(test_stats_init);
EXPORT_SYMBOL(test_stats_update);
EXPORT_SYMBOL(test_stats_print);
EXPORT_SYMBOL(test_case_run);
EXPORT_SYMBOL(test_suite_run);
EXPORT_SYMBOL(test_alloc);
EXPORT_SYMBOL(test_free);
EXPORT_SYMBOL(test_alloc_zero);
EXPORT_SYMBOL(test_alloc_random);
EXPORT_SYMBOL(test_measure_time);
EXPORT_SYMBOL(test_delay_ms);
EXPORT_SYMBOL(test_delay_us);
EXPORT_SYMBOL(test_random_uint);
EXPORT_SYMBOL(test_random_ulong);
EXPORT_SYMBOL(test_load_module);
EXPORT_SYMBOL(test_unload_module);
EXPORT_SYMBOL(test_module_loaded);
EXPORT_SYMBOL(test_file_exists);
EXPORT_SYMBOL(test_file_size);
EXPORT_SYMBOL(test_read_file);
EXPORT_SYMBOL(test_write_file);
EXPORT_SYMBOL(test_pci_device_exists);
EXPORT_SYMBOL(test_pci_read_config);
EXPORT_SYMBOL(test_ioremap);
EXPORT_SYMBOL(test_iounmap);
EXPORT_SYMBOL(test_ioread32);
EXPORT_SYMBOL(test_iowrite32);
EXPORT_SYMBOL(test_generate_pci_config_space);
EXPORT_SYMBOL(test_generate_mmio_pattern);