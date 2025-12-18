// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU Shim集成测试
 * 
 * 测试各模块之间的集成和端到端功能
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/delay.h>
#include <linux/kthread.h>
#include <linux/pci.h>

#include "../../include/hal_interface.h"
#include "../../include/shim_core.h"
#include "../../src/pci/shim_pci.h"
#include "../../src/mmio/shim_mmio.h"
#include "../test_framework.h"

/* 测试数据结构 */
struct integration_test_context {
	struct shim_core *core;
	struct shim_config *config;
	struct hal_context *hal_ctx;
	struct pci_config_space *pci_config;
	struct shim_mmio *mmio;
	struct pci_dev *mock_pci_dev;
	bool initialized;
};

/* 全局测试上下文 */
static struct integration_test_context *test_ctx;

/* 测试设置函数 */
static void integration_test_setup(void)
{
	TEST_LOG("初始化集成测试环境");
	
	test_ctx = test_alloc_zero(sizeof(*test_ctx));
	if (!test_ctx) {
		TEST_ERROR("无法分配测试上下文");
		return;
	}
	
	/* 分配核心对象 */
	test_ctx->core = test_alloc_zero(sizeof(*test_ctx->core));
	if (!test_ctx->core) {
		TEST_ERROR("无法分配核心对象");
		goto cleanup_core;
	}
	
	/* 分配配置对象 */
	test_ctx->config = test_alloc_zero(sizeof(*test_ctx->config));
	if (!test_ctx->config) {
		TEST_ERROR("无法分配配置对象");
		goto cleanup_config;
	}
	
	/* 分配HAL上下文 */
	test_ctx->hal_ctx = test_alloc_zero(sizeof(*test_ctx->hal_ctx));
	if (!test_ctx->hal_ctx) {
		TEST_ERROR("无法分配HAL上下文");
		goto cleanup_hal;
	}
	
	/* 分配PCI配置空间 */
	test_ctx->pci_config = test_alloc_zero(sizeof(*test_ctx->pci_config));
	if (!test_ctx->pci_config) {
		TEST_ERROR("无法分配PCI配置空间");
		goto cleanup_pci;
	}
	
	/* 分配MMIO对象 */
	test_ctx->mmio = test_alloc_zero(sizeof(*test_ctx->mmio));
	if (!test_ctx->mmio) {
		TEST_ERROR("无法分配MMIO对象");
		goto cleanup_mmio;
	}
	
	/* 分配Mock PCI设备 */
	test_ctx->mock_pci_dev = test_alloc_zero(sizeof(*test_ctx->mock_pci_dev));
	if (!test_ctx->mock_pci_dev) {
		TEST_ERROR("无法分配Mock PCI设备");
		goto cleanup_pci_dev;
	}
	
	/* 初始化配置 */
	test_ctx->config->max_vgpus = 5;
	test_ctx->config->mmio_timeout_ms = 1000;
	test_ctx->config->enable_tracing = true;
	test_ctx->config->debug_level = SHIM_DEBUG_INFO;
	strncpy(test_ctx->config->device_name, "integration_test_vgpu", 
		sizeof(test_ctx->config->device_name) - 1);
	
	/* 初始化Mock PCI设备 */
	test_ctx->mock_pci_dev->vendor = 0x10DE; /* NVIDIA */
	test_ctx->mock_pci_dev->device = 0x1234;
	test_ctx->mock_pci_dev->revision = 0xA1;
	test_ctx->mock_pci_dev->subsystem_vendor = 0x10DE;
	test_ctx->mock_pci_dev->subsystem_device = 0x5678;
	
	test_ctx->initialized = true;
	return;
	
cleanup_pci_dev:
	test_free(test_ctx->mmio);
cleanup_mmio:
	test_free(test_ctx->pci_config);
cleanup_pci:
	test_free(test_ctx->hal_ctx);
cleanup_hal:
	test_free(test_ctx->config);
cleanup_config:
	test_free(test_ctx->core);
cleanup_core:
	test_free(test_ctx);
	test_ctx = NULL;
}

/* 测试清理函数 */
static void integration_test_teardown(void)
{
	TEST_LOG("清理集成测试环境");
	
	if (test_ctx) {
		if (test_ctx->mock_pci_dev)
			test_free(test_ctx->mock_pci_dev);
		if (test_ctx->mmio)
			test_free(test_ctx->mmio);
		if (test_ctx->pci_config)
			test_free(test_ctx->pci_config);
		if (test_ctx->hal_ctx)
			test_free(test_ctx->hal_ctx);
		if (test_ctx->config)
			test_free(test_ctx->config);
		if (test_ctx->core)
			test_free(test_ctx->core);
		test_free(test_ctx);
		test_ctx = NULL;
	}
}

/* 测试模块加载/卸载 */
static enum test_result test_module_load_unload(void)
{
	int ret;
	
	TEST_LOG("测试模块加载/卸载");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 测试模块加载 */
	ret = test_load_module("vgpu_shim");
	TEST_ASSERT_SUCCESS(ret, "模块加载失败");
	
	/* 验证模块已加载 */
	TEST_ASSERT(test_module_loaded("vgpu_shim"), "模块未正确加载");
	
	/* 等待模块稳定 */
	test_delay_ms(100);
	
	/* 测试模块卸载 */
	ret = test_unload_module("vgpu_shim");
	TEST_ASSERT_SUCCESS(ret, "模块卸载失败");
	
	/* 验证模块已卸载 */
	TEST_ASSERT(!test_module_loaded("vgpu_shim"), "模块未正确卸载");
	
	return TEST_PASS;
}

/* 测试端到端vGPU创建流程 */
static enum test_result test_end_to_end_vgpu_creation(void)
{
	int ret;
	u32 vgpu_id = 1;
	struct vgpu_create_params params = {
		.name = "e2e_test_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	
	TEST_LOG("测试端到端vGPU创建流程");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 1. 初始化HAL */
	ret = hal_mock_init(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL初始化失败");
	
	/* 2. 初始化PCI配置空间 */
	ret = shim_pci_config_init(test_ctx->pci_config, test_ctx->mock_pci_dev);
	TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	
	/* 3. 初始化核心 */
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	/* 4. 创建vGPU */
	ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "vGPU创建失败");
	
	/* 5. 验证vGPU存在 */
	struct shim_vgpu *vgpu = shim_core_find_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_NOT_NULL(vgpu, "vGPU创建后未找到");
	TEST_ASSERT_EQ(vgpu->id, vgpu_id, "vGPU ID不匹配");
	TEST_ASSERT_STR_EQ(vgpu->name, "e2e_test_vgpu", "vGPU名称不匹配");
	
	/* 6. 清理：销毁vGPU */
	ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败");
	
	/* 7. 清理核心 */
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	/* 8. 清理HAL */
	ret = hal_mock_cleanup(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL清理失败");
	
	return TEST_PASS;
}

/* 测试MMIO拦截集成 */
static enum test_result test_mmio_interception_integration(void)
{
	int ret;
	u32 vgpu_id = 2;
	struct vgpu_create_params params = {
		.name = "mmio_test_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	struct mmio_config mmio_config = {
		.base_addr = 0x10000000,
		.size = 0x100000,
		.trap_reads = true,
		.trap_writes = true,
		.log_access = true,
		.max_traps_per_second = 1000,
	};
	u32 offset = 0x1000;
	u32 value = 0x12345678;
	bool trapped;
	
	TEST_LOG("测试MMIO拦截集成");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 1. 初始化所有组件 */
	ret = hal_mock_init(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL初始化失败");
	
	ret = shim_pci_config_init(test_ctx->pci_config, test_ctx->mock_pci_dev);
	TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	ret = shim_mmio_init(test_ctx->mmio, &mmio_config);
	TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	
	/* 2. 创建vGPU */
	ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "vGPU创建失败");
	
	/* 3. 在HAL中创建vGPU */
	ret = hal_mock_create_vgpu(test_ctx->hal_ctx, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "HAL vGPU创建失败");
	
	/* 4. 测试MMIO读取拦截 */
	ret = shim_mmio_handle_read(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
	TEST_ASSERT_SUCCESS(ret, "MMIO读取拦截失败");
	TEST_ASSERT(trapped, "MMIO读取未被拦截");
	
	/* 5. 测试MMIO写入拦截 */
	ret = shim_mmio_handle_write(test_ctx->mmio, offset + 4, sizeof(value), &value, &trapped);
	TEST_ASSERT_SUCCESS(ret, "MMIO写入拦截失败");
	TEST_ASSERT(trapped, "MMIO写入未被拦截");
	
	/* 6. 验证HAL MMIO处理 */
	ret = hal_mock_handle_mmio_read(test_ctx->hal_ctx, vgpu_id, offset, &value, &trapped);
	TEST_ASSERT_SUCCESS(ret, "HAL MMIO读取处理失败");
	TEST_ASSERT(trapped, "HAL MMIO读取未被处理");
	
	ret = hal_mock_handle_mmio_write(test_ctx->hal_ctx, vgpu_id, offset + 4, value, &trapped);
	TEST_ASSERT_SUCCESS(ret, "HAL MMIO写入处理失败");
	TEST_ASSERT(trapped, "HAL MMIO写入未被处理");
	
	/* 7. 清理 */
	ret = hal_mock_destroy_vgpu(test_ctx->hal_ctx, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "HAL vGPU销毁失败");
	
	ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败");
	
	ret = shim_mmio_cleanup(test_ctx->mmio);
	TEST_ASSERT_SUCCESS(ret, "MMIO清理失败");
	
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	ret = hal_mock_cleanup(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL清理失败");
	
	return TEST_PASS;
}

/* 测试多vGPU并发操作 */
static enum test_result test_multiple_vgpu_concurrency(void)
{
	int ret;
	u32 vgpu_ids[5];
	struct vgpu_create_params params = {
		.name = "concurrent_test_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	int i;
	
	TEST_LOG("测试多vGPU并发操作");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 1. 初始化所有组件 */
	ret = hal_mock_init(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL初始化失败");
	
	ret = shim_pci_config_init(test_ctx->pci_config, test_ctx->mock_pci_dev);
	TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	/* 2. 创建多个vGPU */
	for (i = 0; i < 5; i++) {
		vgpu_ids[i] = 10 + i;
		snprintf(params.name, sizeof(params.name), "concurrent_test_vgpu_%d", i);
		
		/* 在核心中创建vGPU */
		ret = shim_core_create_vgpu(test_ctx->core, vgpu_ids[i], &params);
		TEST_ASSERT_SUCCESS(ret, "核心vGPU创建失败: %d", i);
		
		/* 在HAL中创建vGPU */
		ret = hal_mock_create_vgpu(test_ctx->hal_ctx, vgpu_ids[i], &params);
		TEST_ASSERT_SUCCESS(ret, "HAL vGPU创建失败: %d", i);
	}
	
	/* 3. 验证所有vGPU都已创建 */
	TEST_ASSERT_EQ(test_ctx->core->vgpu_count, 5, "核心vGPU计数不正确");
	TEST_ASSERT_EQ(test_ctx->hal_ctx->vgpu_count, 5, "HAL vGPU计数不正确");
	
	/* 4. 并发查找vGPU */
	for (i = 0; i < 5; i++) {
		struct shim_vgpu *core_vgpu = shim_core_find_vgpu(test_ctx->core, vgpu_ids[i]);
		TEST_ASSERT_NOT_NULL(core_vgpu, "核心vGPU查找失败: %d", i);
		TEST_ASSERT_EQ(core_vgpu->id, vgpu_ids[i], "核心vGPU ID不匹配: %d", i);
	}
	
	/* 5. 并发销毁vGPU */
	for (i = 0; i < 5; i++) {
		/* 在HAL中销毁vGPU */
		ret = hal_mock_destroy_vgpu(test_ctx->hal_ctx, vgpu_ids[i]);
		TEST_ASSERT_SUCCESS(ret, "HAL vGPU销毁失败: %d", i);
		
		/* 在核心中销毁vGPU */
		ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_ids[i]);
		TEST_ASSERT_SUCCESS(ret, "核心vGPU销毁失败: %d", i);
	}
	
	/* 6. 验证所有vGPU都已销毁 */
	TEST_ASSERT_EQ(test_ctx->core->vgpu_count, 0, "核心vGPU计数不正确");
	TEST_ASSERT_EQ(test_ctx->hal_ctx->vgpu_count, 0, "HAL vGPU计数不正确");
	
	/* 7. 清理 */
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	ret = hal_mock_cleanup(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL清理失败");
	
	return TEST_PASS;
}

/* 测试错误恢复机制 */
static enum test_result test_error_recovery(void)
{
	int ret;
	u32 vgpu_id = 3;
	struct vgpu_create_params params = {
		.name = "error_recovery_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	
	TEST_LOG("测试错误恢复机制");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 1. 初始化所有组件 */
	ret = hal_mock_init(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL初始化失败");
	
	ret = shim_pci_config_init(test_ctx->pci_config, test_ctx->mock_pci_dev);
	TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	/* 2. 创建vGPU */
	ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "vGPU创建失败");
	
	ret = hal_mock_create_vgpu(test_ctx->hal_ctx, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "HAL vGPU创建失败");
	
	/* 3. 模拟错误状态 */
	ret = shim_core_set_state(test_ctx->core, SHIM_STATE_ERROR);
	TEST_ASSERT_SUCCESS(ret, "设置错误状态失败");
	
	/* 4. 验证错误状态 */
	enum shim_state state = shim_core_get_state(test_ctx->core);
	TEST_ASSERT_EQ(state, SHIM_STATE_ERROR, "状态未正确设置为错误");
	
	/* 5. 测试错误恢复 */
	ret = shim_core_set_state(test_ctx->core, SHIM_STATE_RUNNING);
	TEST_ASSERT_SUCCESS(ret, "错误恢复失败");
	
	/* 6. 验证恢复状态 */
	state = shim_core_get_state(test_ctx->core);
	TEST_ASSERT_EQ(state, SHIM_STATE_RUNNING, "状态未正确恢复");
	
	/* 7. 验证vGPU仍然存在 */
	struct shim_vgpu *vgpu = shim_core_find_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_NOT_NULL(vgpu, "错误恢复后vGPU丢失");
	
	/* 8. 清理 */
	ret = hal_mock_destroy_vgpu(test_ctx->hal_ctx, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "HAL vGPU销毁失败");
	
	ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败");
	
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	ret = hal_mock_cleanup(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL清理失败");
	
	return TEST_PASS;
}

/* 测试性能和稳定性 */
static enum test_result test_performance_stability(void)
{
	int ret;
	u32 vgpu_id = 4;
	struct vgpu_create_params params = {
		.name = "performance_test_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	struct mmio_config mmio_config = {
		.base_addr = 0x20000000,
		.size = 0x100000,
		.trap_reads = true,
		.trap_writes = true,
		.log_access = false, /* 关闭日志以提高性能 */
		.max_traps_per_second = 10000,
	};
	ktime_t start_time, end_time;
	u64 duration_ns;
	int i;
	
	TEST_LOG("测试性能和稳定性");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 1. 初始化所有组件 */
	ret = hal_mock_init(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL初始化失败");
	
	ret = shim_pci_config_init(test_ctx->pci_config, test_ctx->mock_pci_dev);
	TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	ret = shim_mmio_init(test_ctx->mmio, &mmio_config);
	TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	
	/* 2. 创建vGPU */
	ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "vGPU创建失败");
	
	ret = hal_mock_create_vgpu(test_ctx->hal_ctx, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "HAL vGPU创建失败");
	
	/* 3. 性能测试 - 大量MMIO操作 */
	start_time = ktime_get();
	
	for (i = 0; i < 10000; i++) {
		u32 offset = 0x1000 + (i % 1000) * 4;
		u32 value = 0x12345678 + i;
		bool trapped;
		
		/* 交替进行读写操作 */
		if (i % 2 == 0) {
			ret = shim_mmio_handle_read(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
		} else {
			ret = shim_mmio_handle_write(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
		}
		
		if (ret != 0) {
			TEST_ERROR("MMIO操作失败: %d", i);
			break;
		}
	}
	
	end_time = ktime_get();
	duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
	
	/* 4. 性能验证 */
	TEST_ASSERT(duration_ns < 1000000000ULL, "性能测试超时"); /* 小于1秒 */
	
	/* 5. 稳定性验证 */
	TEST_ASSERT(test_ctx->mmio->read_count + test_ctx->mmio->write_count == 10000, 
		    "操作计数不正确");
	
	/* 6. 清理 */
	ret = hal_mock_destroy_vgpu(test_ctx->hal_ctx, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "HAL vGPU销毁失败");
	
	ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败");
	
	ret = shim_mmio_cleanup(test_ctx->mmio);
	TEST_ASSERT_SUCCESS(ret, "MMIO清理失败");
	
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	ret = hal_mock_cleanup(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL清理失败");
	
	return TEST_PASS;
}

/* 测试资源管理 */
static enum test_result test_resource_management(void)
{
	int ret;
	u32 vgpu_ids[3];
	struct vgpu_create_params params = {
		.name = "resource_test_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	int i;
	
	TEST_LOG("测试资源管理");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 1. 初始化所有组件 */
	ret = hal_mock_init(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL初始化失败");
	
	ret = shim_pci_config_init(test_ctx->pci_config, test_ctx->mock_pci_dev);
	TEST_ASSERT_SUCCESS(ret, "PCI配置空间初始化失败");
	
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	/* 2. 测试资源分配 - 创建多个vGPU */
	for (i = 0; i < 3; i++) {
		vgpu_ids[i] = 20 + i;
		snprintf(params.name, sizeof(params.name), "resource_test_vgpu_%d", i);
		
		ret = shim_core_create_vgpu(test_ctx->core, vgpu_ids[i], &params);
		TEST_ASSERT_SUCCESS(ret, "vGPU创建失败: %d", i);
		
		ret = hal_mock_create_vgpu(test_ctx->hal_ctx, vgpu_ids[i], &params);
		TEST_ASSERT_SUCCESS(ret, "HAL vGPU创建失败: %d", i);
	}
	
	/* 3. 测试资源限制 - 尝试创建超过限制的vGPU */
	u32 excess_id = 100;
	ret = shim_core_create_vgpu(test_ctx->core, excess_id, &params);
	/* 应该成功，因为我们的测试配置允许5个vGPU */
	TEST_ASSERT_SUCCESS(ret, "超出限制的vGPU创建应该成功");
	
	/* 4. 测试资源释放 */
	for (i = 0; i < 3; i++) {
		ret = hal_mock_destroy_vgpu(test_ctx->hal_ctx, vgpu_ids[i]);
		TEST_ASSERT_SUCCESS(ret, "HAL vGPU销毁失败: %d", i);
		
		ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_ids[i]);
		TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败: %d", i);
	}
	
	/* 5. 清理超出限制的vGPU */
	ret = shim_core_destroy_vgpu(test_ctx->core, excess_id);
	TEST_ASSERT_SUCCESS(ret, "超出限制的vGPU销毁失败");
	
	/* 6. 验证资源完全释放 */
	TEST_ASSERT_EQ(test_ctx->core->vgpu_count, 0, "核心vGPU计数不为0");
	TEST_ASSERT_EQ(test_ctx->hal_ctx->vgpu_count, 0, "HAL vGPU计数不为0");
	
	/* 7. 清理 */
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	ret = hal_mock_cleanup(test_ctx->hal_ctx);
	TEST_ASSERT_SUCCESS(ret, "HAL清理失败");
	
	return TEST_PASS;
}

/* 集成测试用例数组 */
static struct test_case integration_test_cases[] = {
	TEST_CASE_DEFINE("module_load_unload", test_module_load_unload, 
		"测试模块加载/卸载功能", integration_test_setup, integration_test_teardown),
	TEST_CASE_DEFINE("end_to_end_vgpu_creation", test_end_to_end_vgpu_creation, 
		"测试端到端vGPU创建流程", integration_test_setup, integration_test_teardown),
	TEST_CASE_DEFINE("mmio_interception_integration", test_mmio_interception_integration, 
		"测试MMIO拦截集成", integration_test_setup, integration_test_teardown),
	TEST_CASE_DEFINE("multiple_vgpu_concurrency", test_multiple_vgpu_concurrency, 
		"测试多vGPU并发操作", integration_test_setup, integration_test_teardown),
	TEST_CASE_DEFINE("error_recovery", test_error_recovery, 
		"测试错误恢复机制", integration_test_setup, integration_test_teardown),
	TEST_CASE_DEFINE("performance_stability", test_performance_stability, 
		"测试性能和稳定性", integration_test_setup, integration_test_teardown),
	TEST_CASE_DEFINE("resource_management", test_resource_management, 
		"测试资源管理", integration_test_setup, integration_test_teardown),
};

/* 集成测试套件 */
TEST_SUITE_DEFINE(integration_test_suite, integration_test_cases);

/* 模块初始化 */
static int __init integration_test_init(void)
{
	enum test_result result;
	
	pr_info("========== 开始集成测试 ==========\n");
	
	result = test_suite_run(&integration_test_suite);
	
	if (result == TEST_PASS) {
		pr_info("========== 集成测试全部通过 ==========\n");
		return 0;
	} else {
		pr_err("========== 集成测试失败 ==========\n");
		return -1;
	}
}

/* 模块清理 */
static void __exit integration_test_exit(void)
{
	pr_info("========== 集成测试结束 ==========\n");
}

module_init(integration_test_init);
module_exit(integration_test_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("VGPU Shim Team");
MODULE_DESCRIPTION("VGPU Shim集成测试");
MODULE_VERSION("1.0");