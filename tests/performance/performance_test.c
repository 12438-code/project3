// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU Shim性能测试
 * 
 * 测试MMIO访问性能和系统响应时间
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/ktime.h>
#include <linux/delay.h>
#include <linux/pci.h>

#include "../../include/hal_interface.h"
#include "../../include/shim_core.h"
#include "../../src/mmio/shim_mmio.h"
#include "../test_framework.h"

/* 性能测试配置 */
#define PERF_TEST_ITERATIONS 100000
#define PERF_TEST_VGPU_COUNT 5
#define PERF_TEST_MMIO_SIZE 0x100000
#define PERF_TEST_TIMEOUT_NS 1000000000ULL  /* 1秒 */

/* 测试数据结构 */
struct perf_test_context {
	struct shim_core *core;
	struct shim_config *config;
	struct hal_context *hal_ctx;
	struct shim_mmio *mmio;
	struct pci_dev *mock_pci_dev;
	u32 vgpu_ids[PERF_TEST_VGPU_COUNT];
	bool initialized;
};

/* 性能统计结构 */
struct perf_stats {
	u64 total_time_ns;
	u64 min_time_ns;
	u64 max_time_ns;
	u64 avg_time_ns;
	u64 ops_per_second;
	u32 iterations;
};

/* 全局测试上下文 */
static struct perf_test_context *test_ctx;

/* 测试设置函数 */
static void perf_test_setup(void)
{
	int i;
	
	TEST_LOG("初始化性能测试环境");
	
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
	test_ctx->config->max_vgpus = PERF_TEST_VGPU_COUNT;
	test_ctx->config->mmio_timeout_ms = 1000;
	test_ctx->config->enable_tracing = false; /* 关闭跟踪以提高性能 */
	test_ctx->config->debug_level = SHIM_DEBUG_ERROR; /* 最低调试级别 */
	strncpy(test_ctx->config->device_name, "perf_test_vgpu", 
		sizeof(test_ctx->config->device_name) - 1);
	
	/* 初始化Mock PCI设备 */
	test_ctx->mock_pci_dev->vendor = 0x10DE; /* NVIDIA */
	test_ctx->mock_pci_dev->device = 0x1234;
	test_ctx->mock_pci_dev->revision = 0xA1;
	test_ctx->mock_pci_dev->subsystem_vendor = 0x10DE;
	test_ctx->mock_pci_dev->subsystem_device = 0x5678;
	
	/* 初始化vGPU ID */
	for (i = 0; i < PERF_TEST_VGPU_COUNT; i++) {
		test_ctx->vgpu_ids[i] = 100 + i;
	}
	
	test_ctx->initialized = true;
	return;
	
cleanup_pci_dev:
	test_free(test_ctx->mmio);
cleanup_mmio:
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
static void perf_test_teardown(void)
{
	TEST_LOG("清理性能测试环境");
	
	if (test_ctx) {
		if (test_ctx->mock_pci_dev)
			test_free(test_ctx->mock_pci_dev);
		if (test_ctx->mmio)
			test_free(test_ctx->mmio);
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

/* 初始化性能统计 */
static void perf_stats_init(struct perf_stats *stats)
{
	if (!stats)
		return;
	
	stats->total_time_ns = 0;
	stats->min_time_ns = ULLONG_MAX;
	stats->max_time_ns = 0;
	stats->avg_time_ns = 0;
	stats->ops_per_second = 0;
	stats->iterations = 0;
}

/* 更新性能统计 */
static void perf_stats_update(struct perf_stats *stats, u64 time_ns)
{
	if (!stats)
		return;
	
	stats->total_time_ns += time_ns;
	stats->iterations++;
	
	if (time_ns < stats->min_time_ns)
		stats->min_time_ns = time_ns;
	
	if (time_ns > stats->max_time_ns)
		stats->max_time_ns = time_ns;
	
	/* 计算平均时间 */
	stats->avg_time_ns = stats->total_time_ns / stats->iterations;
	
	/* 计算每秒操作数 */
	if (stats->total_time_ns > 0) {
		stats->ops_per_second = (stats->iterations * 1000000000ULL) / stats->total_time_ns;
	}
}

/* 打印性能统计 */
static void perf_stats_print(const char *test_name, const struct perf_stats *stats)
{
	if (!test_name || !stats)
		return;
	
	pr_info("========== %s 性能统计 ==========\n", test_name);
	pr_info("迭代次数: %u\n", stats->iterations);
	pr_info("总时间: %llu ns\n", stats->total_time_ns);
	pr_info("最小时间: %llu ns\n", stats->min_time_ns);
	pr_info("最大时间: %llu ns\n", stats->max_time_ns);
	pr_info("平均时间: %llu ns\n", stats->avg_time_ns);
	pr_info("每秒操作数: %llu\n", stats->ops_per_second);
	pr_info("=====================================\n");
}

/* 测试MMIO读取性能 */
static enum test_result test_mmio_read_performance(void)
{
	int ret;
	struct perf_stats stats;
	struct mmio_config mmio_config = {
		.base_addr = 0x30000000,
		.size = PERF_TEST_MMIO_SIZE,
		.trap_reads = true,
		.trap_writes = false,
		.log_access = false,
		.max_traps_per_second = 100000,
	};
	u32 offset, value;
	bool trapped;
	int i;
	
	TEST_LOG("测试MMIO读取性能");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 初始化性能统计 */
	perf_stats_init(&stats);
	
	/* 初始化MMIO */
	ret = shim_mmio_init(test_ctx->mmio, &mmio_config);
	TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	
	/* 执行性能测试 */
	for (i = 0; i < PERF_TEST_ITERATIONS; i++) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		
		/* 生成随机偏移 */
		offset = test_random_uint(0, PERF_TEST_MMIO_SIZE - sizeof(u32));
		
		/* 测量MMIO读取时间 */
		start_time = ktime_get();
		ret = shim_mmio_handle_read(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
		end_time = ktime_get();
		
		TEST_ASSERT_SUCCESS(ret, "MMIO读取失败: %d", i);
		TEST_ASSERT(trapped, "MMIO读取未被拦截: %d", i);
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		perf_stats_update(&stats, duration_ns);
	}
	
	/* 打印性能统计 */
	perf_stats_print("MMIO读取", &stats);
	
	/* 性能验证 */
	TEST_ASSERT(stats.avg_time_ns < 10000, "MMIO读取平均时间过长"); /* 小于10微秒 */
	TEST_ASSERT(stats.ops_per_second > 100000, "MMIO读取每秒操作数过低"); /* 大于10万/秒 */
	
	/* 清理 */
	ret = shim_mmio_cleanup(test_ctx->mmio);
	TEST_ASSERT_SUCCESS(ret, "MMIO清理失败");
	
	return TEST_PASS;
}

/* 测试MMIO写入性能 */
static enum test_result test_mmio_write_performance(void)
{
	int ret;
	struct perf_stats stats;
	struct mmio_config mmio_config = {
		.base_addr = 0x40000000,
		.size = PERF_TEST_MMIO_SIZE,
		.trap_reads = false,
		.trap_writes = true,
		.log_access = false,
		.max_traps_per_second = 100000,
	};
	u32 offset, value;
	bool trapped;
	int i;
	
	TEST_LOG("测试MMIO写入性能");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 初始化性能统计 */
	perf_stats_init(&stats);
	
	/* 初始化MMIO */
	ret = shim_mmio_init(test_ctx->mmio, &mmio_config);
	TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	
	/* 执行性能测试 */
	for (i = 0; i < PERF_TEST_ITERATIONS; i++) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		
		/* 生成随机偏移和值 */
		offset = test_random_uint(0, PERF_TEST_MMIO_SIZE - sizeof(u32));
		value = test_random_uint(0, UINT_MAX);
		
		/* 测量MMIO写入时间 */
		start_time = ktime_get();
		ret = shim_mmio_handle_write(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
		end_time = ktime_get();
		
		TEST_ASSERT_SUCCESS(ret, "MMIO写入失败: %d", i);
		TEST_ASSERT(trapped, "MMIO写入未被拦截: %d", i);
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		perf_stats_update(&stats, duration_ns);
	}
	
	/* 打印性能统计 */
	perf_stats_print("MMIO写入", &stats);
	
	/* 性能验证 */
	TEST_ASSERT(stats.avg_time_ns < 10000, "MMIO写入平均时间过长"); /* 小于10微秒 */
	TEST_ASSERT(stats.ops_per_second > 100000, "MMIO写入每秒操作数过低"); /* 大于10万/秒 */
	
	/* 清理 */
	ret = shim_mmio_cleanup(test_ctx->mmio);
	TEST_ASSERT_SUCCESS(ret, "MMIO清理失败");
	
	return TEST_PASS;
}

/* 测试vGPU创建性能 */
static enum test_result test_vgpu_creation_performance(void)
{
	int ret;
	struct perf_stats stats;
	struct vgpu_create_params params = {
		.name = "perf_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	int i;
	
	TEST_LOG("测试vGPU创建性能");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 初始化性能统计 */
	perf_stats_init(&stats);
	
	/* 初始化核心 */
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	/* 执行性能测试 */
	for (i = 0; i < PERF_TEST_ITERATIONS / 100; i++) { /* 减少迭代次数 */
		ktime_t start_time, end_time;
		u64 duration_ns;
		u32 vgpu_id = 200 + (i % PERF_TEST_VGPU_COUNT);
		
		/* 测量vGPU创建时间 */
		start_time = ktime_get();
		ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
		end_time = ktime_get();
		
		TEST_ASSERT_SUCCESS(ret, "vGPU创建失败: %d", i);
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		perf_stats_update(&stats, duration_ns);
		
		/* 立即销毁vGPU以避免资源耗尽 */
		ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
		TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败: %d", i);
	}
	
	/* 打印性能统计 */
	perf_stats_print("vGPU创建", &stats);
	
	/* 性能验证 */
	TEST_ASSERT(stats.avg_time_ns < 1000000, "vGPU创建平均时间过长"); /* 小于1毫秒 */
	TEST_ASSERT(stats.ops_per_second > 1000, "vGPU创建每秒操作数过低"); /* 大于1千/秒 */
	
	/* 清理 */
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	return TEST_PASS;
}

/* 测试vGPU查找性能 */
static enum test_result test_vgpu_lookup_performance(void)
{
	int ret;
	struct perf_stats stats;
	struct vgpu_create_params params = {
		.name = "lookup_perf_vgpu",
		.bar0_size = 0x1000000,
		.bar1_size = 0x1000,
		.bar2_size = 0x1000,
		.bar3_size = 0x1000,
		.bar4_size = 0x1000,
		.bar5_size = 0x1000,
	};
	int i, j;
	
	TEST_LOG("测试vGPU查找性能");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 初始化性能统计 */
	perf_stats_init(&stats);
	
	/* 初始化核心 */
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	/* 创建多个vGPU */
	for (i = 0; i < PERF_TEST_VGPU_COUNT; i++) {
		snprintf(params.name, sizeof(params.name), "lookup_perf_vgpu_%d", i);
		ret = shim_core_create_vgpu(test_ctx->core, test_ctx->vgpu_ids[i], &params);
		TEST_ASSERT_SUCCESS(ret, "vGPU创建失败: %d", i);
	}
	
	/* 执行性能测试 */
	for (i = 0; i < PERF_TEST_ITERATIONS; i++) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		u32 vgpu_id = test_ctx->vgpu_ids[i % PERF_TEST_VGPU_COUNT];
		struct shim_vgpu *vgpu;
		
		/* 测量vGPU查找时间 */
		start_time = ktime_get();
		vgpu = shim_core_find_vgpu(test_ctx->core, vgpu_id);
		end_time = ktime_get();
		
		TEST_ASSERT_NOT_NULL(vgpu, "vGPU查找失败: %d", i);
		TEST_ASSERT_EQ(vgpu->id, vgpu_id, "vGPU ID不匹配: %d", i);
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		perf_stats_update(&stats, duration_ns);
	}
	
	/* 打印性能统计 */
	perf_stats_print("vGPU查找", &stats);
	
	/* 性能验证 */
	TEST_ASSERT(stats.avg_time_ns < 1000, "vGPU查找平均时间过长"); /* 小于1微秒 */
	TEST_ASSERT(stats.ops_per_second > 1000000, "vGPU查找每秒操作数过低"); /* 大于100万/秒 */
	
	/* 清理 */
	for (j = 0; j < PERF_TEST_VGPU_COUNT; j++) {
		ret = shim_core_destroy_vgpu(test_ctx->core, test_ctx->vgpu_ids[j]);
		TEST_ASSERT_SUCCESS(ret, "vGPU销毁失败: %d", j);
	}
	
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	return TEST_PASS;
}

/* 测试并发MMIO访问性能 */
static enum test_result test_concurrent_mmio_performance(void)
{
	int ret;
	struct perf_stats stats;
	struct mmio_config mmio_config = {
		.base_addr = 0x50000000,
		.size = PERF_TEST_MMIO_SIZE,
		.trap_reads = true,
		.trap_writes = true,
		.log_access = false,
		.max_traps_per_second = 200000,
	};
	u32 offset, value;
	bool trapped;
	int i;
	
	TEST_LOG("测试并发MMIO访问性能");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 初始化性能统计 */
	perf_stats_init(&stats);
	
	/* 初始化MMIO */
	ret = shim_mmio_init(test_ctx->mmio, &mmio_config);
	TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	
	/* 执行并发性能测试 */
	for (i = 0; i < PERF_TEST_ITERATIONS; i++) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		
		/* 生成随机偏移和值 */
		offset = test_random_uint(0, PERF_TEST_MMIO_SIZE - sizeof(u32));
		value = test_random_uint(0, UINT_MAX);
		
		/* 测量并发MMIO操作时间 */
		start_time = ktime_get();
		
		if (i % 2 == 0) {
			ret = shim_mmio_handle_read(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
		} else {
			ret = shim_mmio_handle_write(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
		}
		
		end_time = ktime_get();
		
		TEST_ASSERT_SUCCESS(ret, "并发MMIO操作失败: %d", i);
		TEST_ASSERT(trapped, "并发MMIO操作未被拦截: %d", i);
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		perf_stats_update(&stats, duration_ns);
	}
	
	/* 打印性能统计 */
	perf_stats_print("并发MMIO访问", &stats);
	
	/* 性能验证 */
	TEST_ASSERT(stats.avg_time_ns < 15000, "并发MMIO访问平均时间过长"); /* 小于15微秒 */
	TEST_ASSERT(stats.ops_per_second > 80000, "并发MMIO访问每秒操作数过低"); /* 大于8万/秒 */
	
	/* 清理 */
	ret = shim_mmio_cleanup(test_ctx->mmio);
	TEST_ASSERT_SUCCESS(ret, "MMIO清理失败");
	
	return TEST_PASS;
}

/* 测试内存分配性能 */
static enum test_result test_memory_allocation_performance(void)
{
	struct perf_stats stats;
	void **ptrs;
	size_t sizes[] = {64, 256, 1024, 4096, 16384, 65536};
	size_t size_count = ARRAY_SIZE(sizes);
	int i, j;
	
	TEST_LOG("测试内存分配性能");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 分配指针数组 */
	ptrs = test_alloc(sizeof(void *) * PERF_TEST_ITERATIONS);
	TEST_ASSERT_NOT_NULL(ptrs, "无法分配指针数组");
	
	/* 初始化性能统计 */
	perf_stats_init(&stats);
	
	/* 执行内存分配性能测试 */
	for (i = 0; i < PERF_TEST_ITERATIONS; i++) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		size_t size = sizes[i % size_count];
		
		/* 测量内存分配时间 */
		start_time = ktime_get();
		ptrs[i] = test_alloc(size);
		end_time = ktime_get();
		
		TEST_ASSERT_NOT_NULL(ptrs[i], "内存分配失败: %d", i);
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		perf_stats_update(&stats, duration_ns);
	}
	
	/* 打印分配性能统计 */
	perf_stats_print("内存分配", &stats);
	
	/* 重置统计以测试释放性能 */
	perf_stats_init(&stats);
	
	/* 执行内存释放性能测试 */
	for (i = 0; i < PERF_TEST_ITERATIONS; i++) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		
		/* 测量内存释放时间 */
		start_time = ktime_get();
		test_free(ptrs[i]);
		end_time = ktime_get();
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		perf_stats_update(&stats, duration_ns);
	}
	
	/* 打印释放性能统计 */
	perf_stats_print("内存释放", &stats);
	
	/* 清理 */
	test_free(ptrs);
	
	return TEST_PASS;
}

/* 性能测试用例数组 */
static struct test_case performance_test_cases[] = {
	TEST_CASE_DEFINE("mmio_read_performance", test_mmio_read_performance, 
		"测试MMIO读取性能", perf_test_setup, perf_test_teardown),
	TEST_CASE_DEFINE("mmio_write_performance", test_mmio_write_performance, 
		"测试MMIO写入性能", perf_test_setup, perf_test_teardown),
	TEST_CASE_DEFINE("vgpu_creation_performance", test_vgpu_creation_performance, 
		"测试vGPU创建性能", perf_test_setup, perf_test_teardown),
	TEST_CASE_DEFINE("vgpu_lookup_performance", test_vgpu_lookup_performance, 
		"测试vGPU查找性能", perf_test_setup, perf_test_teardown),
	TEST_CASE_DEFINE("concurrent_mmio_performance", test_concurrent_mmio_performance, 
		"测试并发MMIO访问性能", perf_test_setup, perf_test_teardown),
	TEST_CASE_DEFINE("memory_allocation_performance", test_memory_allocation_performance, 
		"测试内存分配性能", perf_test_setup, perf_test_teardown),
};

/* 性能测试套件 */
TEST_SUITE_DEFINE(performance_test_suite, performance_test_cases);

/* 模块初始化 */
static int __init performance_test_init(void)
{
	enum test_result result;
	
	pr_info("========== 开始性能测试 ==========\n");
	
	result = test_suite_run(&performance_test_suite);
	
	if (result == TEST_PASS) {
		pr_info("========== 性能测试全部通过 ==========\n");
		return 0;
	} else {
		pr_err("========== 性能测试失败 ==========\n");
		return -1;
	}
}

/* 模块清理 */
static void __exit performance_test_exit(void)
{
	pr_info("========== 性能测试结束 ==========\n");
}

module_init(performance_test_init);
module_exit(performance_test_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("VGPU Shim Team");
MODULE_DESCRIPTION("VGPU Shim性能测试");
MODULE_VERSION("1.0");