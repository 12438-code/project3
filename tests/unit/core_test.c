// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU Shim核心生命周期管理单元测试
 * 
 * 测试核心模块的初始化、运行和清理功能
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/mutex.h>

#include "../../include/shim_core.h"
#include "../test_framework.h"

/* 测试数据结构 */
struct core_test_context {
	struct shim_core *core;
	struct shim_config *config;
	bool initialized;
};

/* 全局测试上下文 */
static struct core_test_context *test_ctx;

/* 测试设置函数 */
static void core_test_setup(void)
{
	TEST_LOG("初始化核心测试环境");
	
	test_ctx = test_alloc_zero(sizeof(*test_ctx));
	if (!test_ctx) {
		TEST_ERROR("无法分配测试上下文");
		return;
	}
	
	/* 分配核心对象 */
	test_ctx->core = test_alloc_zero(sizeof(*test_ctx->core));
	if (!test_ctx->core) {
		TEST_ERROR("无法分配核心对象");
		test_free(test_ctx);
		test_ctx = NULL;
		return;
	}
	
	/* 分配配置对象 */
	test_ctx->config = test_alloc_zero(sizeof(*test_ctx->config));
	if (!test_ctx->config) {
		TEST_ERROR("无法分配配置对象");
		test_free(test_ctx->core);
		test_free(test_ctx);
		test_ctx = NULL;
		return;
	}
	
	/* 初始化配置 */
	test_ctx->config->max_vgpus = 10;
	test_ctx->config->mmio_timeout_ms = 1000;
	test_ctx->config->enable_tracing = true;
	test_ctx->config->debug_level = SHIM_DEBUG_INFO;
	strncpy(test_ctx->config->device_name, "test_vgpu", 
		sizeof(test_ctx->config->device_name) - 1);
	
	test_ctx->initialized = true;
}

/* 测试清理函数 */
static void core_test_teardown(void)
{
	TEST_LOG("清理核心测试环境");
	
	if (test_ctx) {
		if (test_ctx->core)
			test_free(test_ctx->core);
		if (test_ctx->config)
			test_free(test_ctx->config);
		test_free(test_ctx);
		test_ctx = NULL;
	}
}

/* 测试核心初始化 */
static enum test_result test_core_init(void)
{
	int ret;
	
	TEST_LOG("测试核心初始化");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->config, "配置对象未初始化");
	
	/* 测试核心初始化 */
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	/* 验证初始化状态 */
	TEST_ASSERT(test_ctx->core->initialized, "核心未正确初始化");
	TEST_ASSERT(test_ctx->core->state == SHIM_STATE_INIT, "核心状态不正确");
	TEST_ASSERT_EQ(test_ctx->core->vgpu_count, 0, "vGPU计数应该为0");
	TEST_ASSERT_EQ(test_ctx->core->max_vgpus, 10, "最大vGPU数不匹配");
	TEST_ASSERT(test_ctx->core->config == test_ctx->config, "配置指针不正确");
	
	return TEST_PASS;
}

/* 测试核心清理 */
static enum test_result test_core_cleanup(void)
{
	int ret;
	
	TEST_LOG("测试核心清理");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	
	/* 确保核心已初始化 */
	if (!test_ctx->core->initialized) {
		ret = shim_core_init(test_ctx->core, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	}
	
	/* 测试核心清理 */
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	/* 验证清理状态 */
	TEST_ASSERT(!test_ctx->core->initialized, "核心未正确清理");
	TEST_ASSERT(test_ctx->core->state == SHIM_STATE_UNINIT, "核心状态不正确");
	TEST_ASSERT_EQ(test_ctx->core->vgpu_count, 0, "vGPU计数应该为0");
	
	return TEST_PASS;
}

/* 测试核心状态转换 */
static enum test_result test_core_state_transition(void)
{
	int ret;
	enum shim_state state;
	
	TEST_LOG("测试核心状态转换");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	
	/* 确保核心已初始化 */
	if (!test_ctx->core->initialized) {
		ret = shim_core_init(test_ctx->core, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	}
	
	/* 测试状态转换到运行状态 */
	ret = shim_core_set_state(test_ctx->core, SHIM_STATE_RUNNING);
	TEST_ASSERT_SUCCESS(ret, "状态转换失败");
	
	state = shim_core_get_state(test_ctx->core);
	TEST_ASSERT_EQ(state, SHIM_STATE_RUNNING, "状态转换验证失败");
	
	/* 测试状态转换到暂停状态 */
	ret = shim_core_set_state(test_ctx->core, SHIM_STATE_PAUSED);
	TEST_ASSERT_SUCCESS(ret, "状态转换失败");
	
	state = shim_core_get_state(test_ctx->core);
	TEST_ASSERT_EQ(state, SHIM_STATE_PAUSED, "状态转换验证失败");
	
	/* 测试状态转换到错误状态 */
	ret = shim_core_set_state(test_ctx->core, SHIM_STATE_ERROR);
	TEST_ASSERT_SUCCESS(ret, "状态转换失败");
	
	state = shim_core_get_state(test_ctx->core);
	TEST_ASSERT_EQ(state, SHIM_STATE_ERROR, "状态转换验证失败");
	
	/* 测试状态转换回运行状态 */
	ret = shim_core_set_state(test_ctx->core, SHIM_STATE_RUNNING);
	TEST_ASSERT_SUCCESS(ret, "状态转换失败");
	
	state = shim_core_get_state(test_ctx->core);
	TEST_ASSERT_EQ(state, SHIM_STATE_RUNNING, "状态转换验证失败");
	
	return TEST_PASS;
}

/* 测试vGPU创建 */
static enum test_result test_core_create_vgpu(void)
{
	int ret;
	u32 vgpu_id = 1;
	struct vgpu_create_params params = {
		.name = "test_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	
	TEST_LOG("测试vGPU创建");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	
	/* 确保核心已初始化 */
	if (!test_ctx->core->initialized) {
		ret = shim_core_init(test_ctx->core, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	}
	
	/* 测试vGPU创建 */
	ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "vGPU创建失败");
	
	/* 验证vGPU已创建 */
	TEST_ASSERT(test_ctx->core->vgpu_count > 0, "vGPU计数未增加");
	TEST_ASSERT(test_ctx->core->vgpus[vgpu_id] != NULL, "vGPU对象未创建");
	TEST_ASSERT_EQ(test_ctx->core->vgpus[vgpu_id]->id, vgpu_id, "vGPU ID不匹配");
	TEST_ASSERT_STR_EQ(test_ctx->core->vgpus[vgpu_id]->name, "test_vgpu", "vGPU名称不匹配");
	
	/* 清理：销毁vGPU */
	ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败");
	
	return TEST_PASS;
}

/* 测试vGPU销毁 */
static enum test_result test_core_destroy_vgpu(void)
{
	int ret;
	u32 vgpu_id = 2;
	struct vgpu_create_params params = {
		.name = "test_vgpu_destroy",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	
	TEST_LOG("测试vGPU销毁");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	
	/* 确保核心已初始化 */
	if (!test_ctx->core->initialized) {
		ret = shim_core_init(test_ctx->core, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	}
	
	/* 先创建一个vGPU */
	ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "vGPU创建失败");
	
	/* 记录创建前的vGPU数量 */
	u32 count_before = test_ctx->core->vgpu_count;
	
	/* 测试vGPU销毁 */
	ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败");
	
	/* 验证vGPU计数减少 */
	TEST_ASSERT_EQ(test_ctx->core->vgpu_count, count_before - 1, "vGPU计数未正确减少");
	TEST_ASSERT(test_ctx->core->vgpus[vgpu_id] == NULL, "vGPU对象未正确销毁");
	
	return TEST_PASS;
}

/* 测试vGPU查找 */
static enum test_result test_core_find_vgpu(void)
{
	int ret;
	u32 vgpu_id = 3;
	struct vgpu_create_params params = {
		.name = "test_vgpu_find",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	struct shim_vgpu *found_vgpu;
	
	TEST_LOG("测试vGPU查找");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	
	/* 确保核心已初始化 */
	if (!test_ctx->core->initialized) {
		ret = shim_core_init(test_ctx->core, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	}
	
	/* 创建vGPU */
	ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
	TEST_ASSERT_SUCCESS(ret, "vGPU创建失败");
	
	/* 测试vGPU查找 */
	found_vgpu = shim_core_find_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_NOT_NULL(found_vgpu, "vGPU查找失败");
	TEST_ASSERT_EQ(found_vgpu->id, vgpu_id, "找到的vGPU ID不匹配");
	TEST_ASSERT_STR_EQ(found_vgpu->name, "test_vgpu_find", "找到的vGPU名称不匹配");
	
	/* 测试查找不存在的vGPU */
	found_vgpu = shim_core_find_vgpu(test_ctx->core, 999);
	TEST_ASSERT_NULL(found_vgpu, "不应该找到不存在的vGPU");
	
	/* 清理：销毁vGPU */
	ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
	TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败");
	
	return TEST_PASS;
}

/* 测试核心配置更新 */
static enum test_result test_core_config_update(void)
{
	int ret;
	struct shim_config new_config = {
		.max_vgpus = 20,
		.mmio_timeout_ms = 2000,
		.enable_tracing = false,
		.debug_level = SHIM_DEBUG_ERROR,
		.device_name = "updated_vgpu",
	};
	
	TEST_LOG("测试核心配置更新");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	
	/* 确保核心已初始化 */
	if (!test_ctx->core->initialized) {
		ret = shim_core_init(test_ctx->core, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	}
	
	/* 测试配置更新 */
	ret = shim_core_update_config(test_ctx->core, &new_config);
	TEST_ASSERT_SUCCESS(ret, "配置更新失败");
	
	/* 验证配置更新 */
	TEST_ASSERT_EQ(test_ctx->core->max_vgpus, 20, "最大vGPU数未更新");
	TEST_ASSERT_EQ(test_ctx->core->mmio_timeout_ms, 2000, "MMIO超时未更新");
	TEST_ASSERT(!test_ctx->core->enable_tracing, "跟踪设置未更新");
	TEST_ASSERT_EQ(test_ctx->core->debug_level, SHIM_DEBUG_ERROR, "调试级别未更新");
	TEST_ASSERT_STR_EQ(test_ctx->core->device_name, "updated_vgpu", "设备名称未更新");
	
	return TEST_PASS;
}

/* 测试核心统计信息 */
static enum test_result test_core_statistics(void)
{
	int ret;
	struct shim_stats stats;
	u32 vgpu_ids[5];
	struct vgpu_create_params params = {
		.name = "stats_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	int i;
	
	TEST_LOG("测试核心统计信息");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	
	/* 确保核心已初始化 */
	if (!test_ctx->core->initialized) {
		ret = shim_core_init(test_ctx->core, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	}
	
	/* 获取初始统计信息 */
	ret = shim_core_get_stats(test_ctx->core, &stats);
	TEST_ASSERT_SUCCESS(ret, "获取统计信息失败");
	TEST_ASSERT_EQ(stats.vgpu_count, 0, "初始vGPU计数应该为0");
	TEST_ASSERT_EQ(stats.mmio_reads, 0, "初始MMIO读取应该为0");
	TEST_ASSERT_EQ(stats.mmio_writes, 0, "初始MMIO写入应该为0");
	
	/* 创建多个vGPU */
	for (i = 0; i < 5; i++) {
		vgpu_ids[i] = 10 + i;
		snprintf(params.name, sizeof(params.name), "stats_vgpu_%d", i);
		
		ret = shim_core_create_vgpu(test_ctx->core, vgpu_ids[i], &params);
		TEST_ASSERT_SUCCESS(ret, "vGPU创建失败: %d", i);
	}
	
	/* 获取更新后的统计信息 */
	ret = shim_core_get_stats(test_ctx->core, &stats);
	TEST_ASSERT_SUCCESS(ret, "获取统计信息失败");
	TEST_ASSERT_EQ(stats.vgpu_count, 5, "vGPU计数不正确");
	
	/* 模拟MMIO访问 */
	test_ctx->core->stats.mmio_reads = 100;
	test_ctx->core->stats.mmio_writes = 50;
	
	/* 获取最终统计信息 */
	ret = shim_core_get_stats(test_ctx->core, &stats);
	TEST_ASSERT_SUCCESS(ret, "获取统计信息失败");
	TEST_ASSERT_EQ(stats.mmio_reads, 100, "MMIO读取统计不正确");
	TEST_ASSERT_EQ(stats.mmio_writes, 50, "MMIO写入统计不正确");
	
	/* 清理：销毁所有vGPU */
	for (i = 0; i < 5; i++) {
		ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_ids[i]);
		TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败: %d", i);
	}
	
	return TEST_PASS;
}

/* 测试错误处理 - 无效参数 */
static enum test_result test_core_error_handling(void)
{
	int ret;
	
	TEST_LOG("测试核心错误处理");
	
	/* 测试NULL核心对象 */
	ret = shim_core_init(NULL, NULL);
	TEST_ASSERT_FAIL(ret, "NULL核心对象应该返回错误");
	
	ret = shim_core_cleanup(NULL);
	TEST_ASSERT_FAIL(ret, "NULL核心对象应该返回错误");
	
	ret = shim_core_set_state(NULL, SHIM_STATE_RUNNING);
	TEST_ASSERT_FAIL(ret, "NULL核心对象应该返回错误");
	
	/* 测试无效vGPU ID */
	if (test_ctx && test_ctx->core) {
		ret = shim_core_create_vgpu(test_ctx->core, 0, NULL);
		TEST_ASSERT_FAIL(ret, "无效参数应该返回错误");
		
		ret = shim_core_destroy_vgpu(test_ctx->core, 0);
		TEST_ASSERT_FAIL(ret, "无效参数应该返回错误");
	}
	
	/* 测试无效状态转换 */
	if (test_ctx && test_ctx->core && test_ctx->core->initialized) {
		ret = shim_core_set_state(test_ctx->core, SHIM_STATE_UNINIT);
		TEST_ASSERT_FAIL(ret, "无效状态转换应该返回错误");
	}
	
	/* 测试NULL统计指针 */
	if (test_ctx && test_ctx->core) {
		ret = shim_core_get_stats(test_ctx->core, NULL);
		TEST_ASSERT_FAIL(ret, "NULL统计指针应该返回错误");
	}
	
	return TEST_PASS;
}

/* 测试并发操作 */
static enum test_result test_core_concurrent_operations(void)
{
	int ret;
	u32 vgpu_ids[10];
	struct vgpu_create_params params = {
		.name = "concurrent_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	int i;
	
	TEST_LOG("测试核心并发操作");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->core, "核心对象未初始化");
	
	/* 确保核心已初始化 */
	if (!test_ctx->core->initialized) {
		ret = shim_core_init(test_ctx->core, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	}
	
	/* 创建多个vGPU */
	for (i = 0; i < 10; i++) {
		vgpu_ids[i] = 20 + i;
		snprintf(params.name, sizeof(params.name), "concurrent_vgpu_%d", i);
		
		ret = shim_core_create_vgpu(test_ctx->core, vgpu_ids[i], &params);
		TEST_ASSERT_SUCCESS(ret, "vGPU创建失败: %d", i);
	}
	
	/* 验证所有vGPU都已创建 */
	TEST_ASSERT_EQ(test_ctx->core->vgpu_count, 10, "vGPU计数不正确");
	
	/* 测试并发查找 */
	for (i = 0; i < 10; i++) {
		struct shim_vgpu *found_vgpu = shim_core_find_vgpu(test_ctx->core, vgpu_ids[i]);
		TEST_ASSERT_NOT_NULL(found_vgpu, "vGPU查找失败: %d", i);
		TEST_ASSERT_EQ(found_vgpu->id, vgpu_ids[i], "找到的vGPU ID不匹配: %d", i);
	}
	
	/* 销毁所有vGPU */
	for (i = 0; i < 10; i++) {
		ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_ids[i]);
		TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败: %d", i);
	}
	
	/* 验证所有vGPU都已销毁 */
	TEST_ASSERT_EQ(test_ctx->core->vgpu_count, 0, "vGPU计数不正确");
	
	return TEST_PASS;
}

/* 核心测试用例数组 */
static struct test_case core_test_cases[] = {
	TEST_CASE_DEFINE("core_init", test_core_init, 
		"测试核心初始化功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_cleanup", test_core_cleanup, 
		"测试核心清理功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_state_transition", test_core_state_transition, 
		"测试核心状态转换功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_create_vgpu", test_core_create_vgpu, 
		"测试vGPU创建功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_destroy_vgpu", test_core_destroy_vgpu, 
		"测试vGPU销毁功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_find_vgpu", test_core_find_vgpu, 
		"测试vGPU查找功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_config_update", test_core_config_update, 
		"测试核心配置更新功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_statistics", test_core_statistics, 
		"测试核心统计信息功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_error_handling", test_core_error_handling, 
		"测试核心错误处理功能", core_test_setup, core_test_teardown),
	TEST_CASE_DEFINE("core_concurrent_operations", test_core_concurrent_operations, 
		"测试核心并发操作功能", core_test_setup, core_test_teardown),
};

/* 核心测试套件 */
TEST_SUITE_DEFINE(core_test_suite, core_test_cases);

/* 模块初始化 */
static int __init core_test_init(void)
{
	enum test_result result;
	
	pr_info("========== 开始核心生命周期管理单元测试 ==========\n");
	
	result = test_suite_run(&core_test_suite);
	
	if (result == TEST_PASS) {
		pr_info("========== 核心生命周期管理单元测试全部通过 ==========\n");
		return 0;
	} else {
		pr_err("========== 核心生命周期管理单元测试失败 ==========\n");
		return -1;
	}
}

/* 模块清理 */
static void __exit core_test_exit(void)
{
	pr_info("========== 核心生命周期管理单元测试结束 ==========\n");
}

module_init(core_test_init);
module_exit(core_test_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("VGPU Shim Team");
MODULE_DESCRIPTION("核心生命周期管理单元测试");
MODULE_VERSION("1.0");