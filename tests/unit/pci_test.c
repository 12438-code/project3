// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU Shim PCI配置空间单元测试
 * 
 * 测试PCI配置空间操作的正确性
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/pci.h>

#include "../../include/hal_interface.h"
#include "../../src/pci/shim_pci.h"
#include "../test_framework.h"

/* 测试数据结构 */
struct pci_test_context {
	struct pci_dev *mock_dev;
	struct pci_config_space *config_space;
	bool initialized;
};

/* 全局测试上下文 */
static struct pci_test_context *test_ctx;

/* 测试设置函数 */
static void pci_test_setup(void)
{
	TEST_LOG("初始化PCI测试环境");
	
	test_ctx = test_alloc_zero(sizeof(*test_ctx));
	if (!test_ctx) {
		TEST_ERROR("无法分配测试上下文");
		return;
	}
	
	/* 分配配置空间 */
	test_ctx->config_space = test_alloc_zero(sizeof(*test_ctx->config_space));
	if (!test_ctx->config_space) {
		TEST_ERROR("无法分配PCI配置空间");
		test_free(test_ctx);
		test_ctx = NULL;
		return;
	}
	
	/* 初始化Mock PCI设备 */
	test_ctx->mock_dev = test_alloc_zero(sizeof(*test_ctx->mock_dev));
	if (!test_ctx->mock_dev) {
		TEST_ERROR("无法分配Mock PCI设备");
		test_free(test_ctx->config_space);
		test_free(test_ctx);
		test_ctx = NULL;
		return;
	}
	
	/* 设置Mock设备的基本信息 */
	test_ctx->mock_dev->vendor = 0x10DE; /* NVIDIA */
	test_ctx->mock_dev->device = 0x1234;
	test_ctx->mock_dev->revision = 0xA1;
	test_ctx->mock_dev->subsystem_vendor = 0x10DE;
	test_ctx->mock_dev->subsystem_device = 0x5678;
	
	test_ctx->initialized = true;
}

/* 测试清理函数 */
static void pci_test_teardown(void)
{
	TEST_LOG("清理PCI测试环境");
	
	if (test_ctx) {
		if (test_ctx->config_space)
			test_free(test_ctx->config_space);
		if (test_ctx->mock_dev)
			test_free(test_ctx->mock_dev);
		test_free(test_ctx);
		test_ctx = NULL;
	}
}

/* 测试PCI配置空间初始化 */
static enum test_result test_pci_config_init(void)
{
	int ret;
	
	TEST_LOG("测试PCI配置空间初始化");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mock_dev, "Mock PCI设备未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->config_space, "配置空间未初始化");
	
	/* 测试配置空间初始化 */
	ret = shim_pci_config_init(test_ctx->config_space, test_ctx->mock_dev);
	TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	
	/* 验证基本配置 */
	TEST_ASSERT_EQ(test_ctx->config_space->vendor_id, 0x10DE, "厂商ID不匹配");
	TEST_ASSERT_EQ(test_ctx->config_space->device_id, 0x1234, "设备ID不匹配");
	TEST_ASSERT_EQ(test_ctx->config_space->revision_id, 0xA1, "修订ID不匹配");
	TEST_ASSERT_EQ(test_ctx->config_space->subsystem_vendor_id, 0x10DE, "子系统厂商ID不匹配");
	TEST_ASSERT_EQ(test_ctx->config_space->subsystem_device_id, 0x5678, "子系统设备ID不匹配");
	
	return TEST_PASS;
}

/* 测试PCI配置空间读取 */
static enum test_result test_pci_config_read(void)
{
	int ret;
	u32 value;
	u16 value16;
	u8 value8;
	
	TEST_LOG("测试PCI配置空间读取");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 确保配置空间已初始化 */
	if (!test_ctx->config_space->initialized) {
		ret = shim_pci_config_init(test_ctx->config_space, test_ctx->mock_dev);
		TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	}
	
	/* 测试32位读取 */
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0, &value);
	TEST_ASSERT_SUCCESS(ret, "32位配置读取失败");
	TEST_ASSERT_EQ(value & 0xFFFF, 0x10DE, "厂商ID读取错误");
	TEST_ASSERT_EQ((value >> 16) & 0xFFFF, 0x1234, "设备ID读取错误");
	
	/* 测试16位读取 */
	ret = shim_pci_config_read_word(test_ctx->config_space, 0, &value16);
	TEST_ASSERT_SUCCESS(ret, "16位配置读取失败");
	TEST_ASSERT_EQ(value16, 0x10DE, "厂商ID读取错误");
	
	ret = shim_pci_config_read_word(test_ctx->config_space, 2, &value16);
	TEST_ASSERT_SUCCESS(ret, "16位配置读取失败");
	TEST_ASSERT_EQ(value16, 0x1234, "设备ID读取错误");
	
	/* 测试8位读取 */
	ret = shim_pci_config_read_byte(test_ctx->config_space, 0, &value8);
	TEST_ASSERT_SUCCESS(ret, "8位配置读取失败");
	TEST_ASSERT_EQ(value8, 0xDE, "厂商ID低字节读取错误");
	
	ret = shim_pci_config_read_byte(test_ctx->config_space, 1, &value8);
	TEST_ASSERT_SUCCESS(ret, "8位配置读取失败");
	TEST_ASSERT_EQ(value8, 0x10, "厂商ID高字节读取错误");
	
	return TEST_PASS;
}

/* 测试PCI配置空间写入 */
static enum test_result test_pci_config_write(void)
{
	int ret;
	u32 value32;
	u16 value16;
	u8 value8;
	u32 read_back;
	
	TEST_LOG("测试PCI配置空间写入");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 确保配置空间已初始化 */
	if (!test_ctx->config_space->initialized) {
		ret = shim_pci_config_init(test_ctx->config_space, test_ctx->mock_dev);
		TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	}
	
	/* 测试8位写入 */
	value8 = 0x55;
	ret = shim_pci_config_write_byte(test_ctx->config_space, 0x40, value8);
	TEST_ASSERT_SUCCESS(ret, "8位配置写入失败");
	
	ret = shim_pci_config_read_byte(test_ctx->config_space, 0x40, &value8);
	TEST_ASSERT_SUCCESS(ret, "8位配置读取失败");
	TEST_ASSERT_EQ(value8, 0x55, "8位写入验证失败");
	
	/* 测试16位写入 */
	value16 = 0x1234;
	ret = shim_pci_config_write_word(test_ctx->config_space, 0x42, value16);
	TEST_ASSERT_SUCCESS(ret, "16位配置写入失败");
	
	ret = shim_pci_config_read_word(test_ctx->config_space, 0x42, &value16);
	TEST_ASSERT_SUCCESS(ret, "16位配置读取失败");
	TEST_ASSERT_EQ(value16, 0x1234, "16位写入验证失败");
	
	/* 测试32位写入 */
	value32 = 0xABCDEF12;
	ret = shim_pci_config_write_dword(test_ctx->config_space, 0x44, value32);
	TEST_ASSERT_SUCCESS(ret, "32位配置写入失败");
	
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0x44, &read_back);
	TEST_ASSERT_SUCCESS(ret, "32位配置读取失败");
	TEST_ASSERT_EQ(read_back, 0xABCDEF12, "32位写入验证失败");
	
	return TEST_PASS;
}

/* 测试PCI BAR配置 */
static enum test_result test_pci_bar_config(void)
{
	int ret;
	u32 bar_value;
	int bar_idx;
	
	TEST_LOG("测试PCI BAR配置");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 确保配置空间已初始化 */
	if (!test_ctx->config_space->initialized) {
		ret = shim_pci_config_init(test_ctx->config_space, test_ctx->mock_dev);
		TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	}
	
	/* 测试BAR0配置（32位内存空间） */
	bar_idx = 0;
	ret = shim_pci_config_bar(test_ctx->config_space, bar_idx, 
				  0x10000000, 0x1000000, PCI_BAR_MEM32);
	TEST_ASSERT_SUCCESS(ret, "BAR0配置失败");
	
	/* 验证BAR0值 */
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0x10 + bar_idx * 4, &bar_value);
	TEST_ASSERT_SUCCESS(ret, "BAR0读取失败");
	TEST_ASSERT_EQ(bar_value & 0xFFFFFFF0, 0x10000000, "BAR0地址不匹配");
	TEST_ASSERT_EQ(bar_value & 0x1, 0x0, "BAR0类型不匹配");
	
	/* 测试BAR1配置（I/O空间） */
	bar_idx = 1;
	ret = shim_pci_config_bar(test_ctx->config_space, bar_idx, 
				  0x1000, 0x100, PCI_BAR_IO);
	TEST_ASSERT_SUCCESS(ret, "BAR1配置失败");
	
	/* 验证BAR1值 */
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0x10 + bar_idx * 4, &bar_value);
	TEST_ASSERT_SUCCESS(ret, "BAR1读取失败");
	TEST_ASSERT_EQ(bar_value & 0xFFFFFFFC, 0x1000, "BAR1地址不匹配");
	TEST_ASSERT_EQ(bar_value & 0x1, 0x1, "BAR1类型不匹配");
	
	/* 测试BAR2配置（64位内存空间） */
	bar_idx = 2;
	ret = shim_pci_config_bar(test_ctx->config_space, bar_idx, 
				  0x20000000, 0x2000000, PCI_BAR_MEM64);
	TEST_ASSERT_SUCCESS(ret, "BAR2配置失败");
	
	/* 验证BAR2低32位 */
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0x10 + bar_idx * 4, &bar_value);
	TEST_ASSERT_SUCCESS(ret, "BAR2低32位读取失败");
	TEST_ASSERT_EQ(bar_value & 0xFFFFFFF0, 0x20000000, "BAR2地址不匹配");
	
	/* 验证BAR2高32位 */
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0x10 + (bar_idx + 1) * 4, &bar_value);
	TEST_ASSERT_SUCCESS(ret, "BAR2高32位读取失败");
	TEST_ASSERT_EQ(bar_value, 0x0, "BAR2高32位不匹配");
	
	return TEST_PASS;
}

/* 测试PCI能力配置 */
static enum test_result test_pci_capability_config(void)
{
	int ret;
	u32 cap_offset;
	u8 cap_id, next_ptr;
	
	TEST_LOG("测试PCI能力配置");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 确保配置空间已初始化 */
	if (!test_ctx->config_space->initialized) {
		ret = shim_pci_config_init(test_ctx->config_space, test_ctx->mock_dev);
		TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	}
	
	/* 测试添加电源管理能力 */
	ret = shim_pci_add_capability(test_ctx->config_space, PCI_CAP_ID_PM, &cap_offset);
	TEST_ASSERT_SUCCESS(ret, "添加电源管理能力失败");
	TEST_ASSERT(cap_offset >= 0x40, "能力偏移无效");
	
	/* 验证能力ID */
	ret = shim_pci_config_read_byte(test_ctx->config_space, cap_offset, &cap_id);
	TEST_ASSERT_SUCCESS(ret, "读取能力ID失败");
	TEST_ASSERT_EQ(cap_id, PCI_CAP_ID_PM, "能力ID不匹配");
	
	/* 验证下一个能力指针 */
	ret = shim_pci_config_read_byte(test_ctx->config_space, cap_offset + 1, &next_ptr);
	TEST_ASSERT_SUCCESS(ret, "读取下一个能力指针失败");
	
	/* 测试添加MSI能力 */
	ret = shim_pci_add_capability(test_ctx->config_space, PCI_CAP_ID_MSI, &cap_offset);
	TEST_ASSERT_SUCCESS(ret, "添加MSI能力失败");
	
	/* 验证MSI能力ID */
	ret = shim_pci_config_read_byte(test_ctx->config_space, cap_offset, &cap_id);
	TEST_ASSERT_SUCCESS(ret, "读取MSI能力ID失败");
	TEST_ASSERT_EQ(cap_id, PCI_CAP_ID_MSI, "MSI能力ID不匹配");
	
	return TEST_PASS;
}

/* 测试PCI中断配置 */
static enum test_result test_pci_interrupt_config(void)
{
	int ret;
	u8 int_line, int_pin;
	
	TEST_LOG("测试PCI中断配置");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 确保配置空间已初始化 */
	if (!test_ctx->config_space->initialized) {
		ret = shim_pci_config_init(test_ctx->config_space, test_ctx->mock_dev);
		TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	}
	
	/* 测试中断线配置 */
	int_line = 5;
	ret = shim_pci_config_write_byte(test_ctx->config_space, 0x3C, int_line);
	TEST_ASSERT_SUCCESS(ret, "中断线配置失败");
	
	ret = shim_pci_config_read_byte(test_ctx->config_space, 0x3C, &int_line);
	TEST_ASSERT_SUCCESS(ret, "中断线读取失败");
	TEST_ASSERT_EQ(int_line, 5, "中断线配置验证失败");
	
	/* 测试中断引脚配置 */
	int_pin = 1; /* INTA# */
	ret = shim_pci_config_write_byte(test_ctx->config_space, 0x3D, int_pin);
	TEST_ASSERT_SUCCESS(ret, "中断引脚配置失败");
	
	ret = shim_pci_config_read_byte(test_ctx->config_space, 0x3D, &int_pin);
	TEST_ASSERT_SUCCESS(ret, "中断引脚读取失败");
	TEST_ASSERT_EQ(int_pin, 1, "中断引脚配置验证失败");
	
	return TEST_PASS;
}

/* 测试PCI配置空间验证 */
static enum test_result test_pci_config_validation(void)
{
	int ret;
	bool valid;
	
	TEST_LOG("测试PCI配置空间验证");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 确保配置空间已初始化 */
	if (!test_ctx->config_space->initialized) {
		ret = shim_pci_config_init(test_ctx->config_space, test_ctx->mock_dev);
		TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	}
	
	/* 测试配置空间验证 */
	ret = shim_pci_config_validate(test_ctx->config_space, &valid);
	TEST_ASSERT_SUCCESS(ret, "配置空间验证失败");
	TEST_ASSERT(valid, "配置空间验证失败");
	
	/* 测试无效配置空间 */
	test_ctx->config_space->vendor_id = 0x0000; /* 无效厂商ID */
	ret = shim_pci_config_validate(test_ctx->config_space, &valid);
	TEST_ASSERT_SUCCESS(ret, "配置空间验证失败");
	TEST_ASSERT(!valid, "应该检测到无效配置");
	
	/* 恢复有效配置 */
	test_ctx->config_space->vendor_id = 0x10DE;
	ret = shim_pci_config_validate(test_ctx->config_space, &valid);
	TEST_ASSERT_SUCCESS(ret, "配置空间验证失败");
	TEST_ASSERT(valid, "配置空间应该有效");
	
	return TEST_PASS;
}

/* 测试PCI配置空间保存和恢复 */
static enum test_result test_pci_config_save_restore(void)
{
	int ret;
	struct pci_config_space *saved_config;
	u32 original_value, modified_value, restored_value;
	
	TEST_LOG("测试PCI配置空间保存和恢复");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 确保配置空间已初始化 */
	if (!test_ctx->config_space->initialized) {
		ret = shim_pci_config_init(test_ctx->config_space, test_ctx->mock_dev);
		TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	}
	
	/* 分配保存空间 */
	saved_config = test_alloc(sizeof(*saved_config));
	TEST_ASSERT_NOT_NULL(saved_config, "无法分配保存配置空间");
	
	/* 读取原始值 */
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0x40, &original_value);
	TEST_ASSERT_SUCCESS(ret, "读取原始配置失败");
	
	/* 保存配置 */
	ret = shim_pci_config_save(test_ctx->config_space, saved_config);
	TEST_ASSERT_SUCCESS(ret, "配置保存失败");
	
	/* 修改配置 */
	modified_value = original_value ^ 0xFFFFFFFF;
	ret = shim_pci_config_write_dword(test_ctx->config_space, 0x40, modified_value);
	TEST_ASSERT_SUCCESS(ret, "配置修改失败");
	
	/* 验证修改 */
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0x40, &restored_value);
	TEST_ASSERT_SUCCESS(ret, "读取修改后配置失败");
	TEST_ASSERT_EQ(restored_value, modified_value, "配置修改验证失败");
	
	/* 恢复配置 */
	ret = shim_pci_config_restore(test_ctx->config_space, saved_config);
	TEST_ASSERT_SUCCESS(ret, "配置恢复失败");
	
	/* 验证恢复 */
	ret = shim_pci_config_read_dword(test_ctx->config_space, 0x40, &restored_value);
	TEST_ASSERT_SUCCESS(ret, "读取恢复后配置失败");
	TEST_ASSERT_EQ(restored_value, original_value, "配置恢复验证失败");
	
	/* 清理 */
	test_free(saved_config);
	
	return TEST_PASS;
}

/* 测试错误处理 - 无效参数 */
static enum test_result test_pci_error_handling(void)
{
	int ret;
	u32 value;
	bool valid;
	
	TEST_LOG("测试PCI错误处理");
	
	/* 测试NULL配置空间 */
	ret = shim_pci_config_init(NULL, NULL);
	TEST_ASSERT_FAIL(ret, "NULL配置空间应该返回错误");
	
	ret = shim_pci_config_read_dword(NULL, 0, &value);
	TEST_ASSERT_FAIL(ret, "NULL配置空间应该返回错误");
	
	ret = shim_pci_config_write_dword(NULL, 0, 0);
	TEST_ASSERT_FAIL(ret, "NULL配置空间应该返回错误");
	
	ret = shim_pci_config_validate(NULL, &valid);
	TEST_ASSERT_FAIL(ret, "NULL配置空间应该返回错误");
	
	/* 测试无效偏移 */
	if (test_ctx && test_ctx->config_space) {
		ret = shim_pci_config_read_dword(test_ctx->config_space, 0x100, &value);
		TEST_ASSERT_FAIL(ret, "无效偏移应该返回错误");
		
		ret = shim_pci_config_write_dword(test_ctx->config_space, 0x100, 0);
		TEST_ASSERT_FAIL(ret, "无效偏移应该返回错误");
	}
	
	/* 测试NULL值指针 */
	if (test_ctx && test_ctx->config_space) {
		ret = shim_pci_config_read_dword(test_ctx->config_space, 0, NULL);
		TEST_ASSERT_FAIL(ret, "NULL值指针应该返回错误");
		
		ret = shim_pci_config_validate(test_ctx->config_space, NULL);
		TEST_ASSERT_FAIL(ret, "NULL验证指针应该返回错误");
	}
	
	return TEST_PASS;
}

/* PCI测试用例数组 */
static struct test_case pci_test_cases[] = {
	TEST_CASE_DEFINE("pci_config_init", test_pci_config_init, 
		"测试PCI配置空间初始化功能", pci_test_setup, pci_test_teardown),
	TEST_CASE_DEFINE("pci_config_read", test_pci_config_read, 
		"测试PCI配置空间读取功能", pci_test_setup, pci_test_teardown),
	TEST_CASE_DEFINE("pci_config_write", test_pci_config_write, 
		"测试PCI配置空间写入功能", pci_test_setup, pci_test_teardown),
	TEST_CASE_DEFINE("pci_bar_config", test_pci_bar_config, 
		"测试PCI BAR配置功能", pci_test_setup, pci_test_teardown),
	TEST_CASE_DEFINE("pci_capability_config", test_pci_capability_config, 
		"测试PCI能力配置功能", pci_test_setup, pci_test_teardown),
	TEST_CASE_DEFINE("pci_interrupt_config", test_pci_interrupt_config, 
		"测试PCI中断配置功能", pci_test_setup, pci_test_teardown),
	TEST_CASE_DEFINE("pci_config_validation", test_pci_config_validation, 
		"测试PCI配置空间验证功能", pci_test_setup, pci_test_teardown),
	TEST_CASE_DEFINE("pci_config_save_restore", test_pci_config_save_restore, 
		"测试PCI配置空间保存和恢复功能", pci_test_setup, pci_test_teardown),
	TEST_CASE_DEFINE("pci_error_handling", test_pci_error_handling, 
		"测试PCI错误处理功能", pci_test_setup, pci_test_teardown),
};

/* PCI测试套件 */
TEST_SUITE_DEFINE(pci_test_suite, pci_test_cases);

/* 模块初始化 */
static int __init pci_test_init(void)
{
	enum test_result result;
	
	pr_info("========== 开始PCI配置空间单元测试 ==========\n");
	
	result = test_suite_run(&pci_test_suite);
	
	if (result == TEST_PASS) {
		pr_info("========== PCI配置空间单元测试全部通过 ==========\n");
		return 0;
	} else {
		pr_err("========== PCI配置空间单元测试失败 ==========\n");
		return -1;
	}
}

/* 模块清理 */
static void __exit pci_test_exit(void)
{
	pr_info("========== PCI配置空间单元测试结束 ==========\n");
}

module_init(pci_test_init);
module_exit(pci_test_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("VGPU Shim Team");
MODULE_DESCRIPTION("PCI配置空间单元测试");
MODULE_VERSION("1.0");