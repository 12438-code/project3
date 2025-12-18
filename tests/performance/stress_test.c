// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU Shim压力测试
 * 
 * 测试系统在高负载下的稳定性和可靠性
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/ktime.h>
#include <linux/delay.h>
#include <linux/kthread.h>
#include <linux/pci.h>
#include <linux/mm.h>

#include "../../include/hal_interface.h"
#include "../../include/shim_core.h"
#include "../../src/mmio/shim_mmio.h"
#include "../test_framework.h"

/* 压力测试配置 */
#define STRESS_TEST_DURATION_MS 30000        /* 30秒 */
#define STRESS_THREAD_COUNT 8                /* 8个并发线程 */
#define STRESS_VGPU_COUNT 20                /* 20个vGPU */
#define STRESS_MMIO_SIZE 0x1000000          /* 16MB MMIO空间 */
#define STRESS_OPERATIONS_PER_THREAD 10000  /* 每线程10000次操作 */

/* 压力测试线程数据 */
struct stress_thread_data {
	int thread_id;
	struct task_struct *task;
	atomic_t should_stop;
	atomic_t operations_completed;
	atomic_t errors_encountered;
	u64 total_time_ns;
	struct completion completion;
};

/* 测试数据结构 */
struct stress_test_context {
	struct shim_core *core;
	struct shim_config *config;
	struct hal_context *hal_ctx;
	struct shim_mmio *mmio;
	struct pci_dev *mock_pci_dev;
	u32 vgpu_ids[STRESS_VGPU_COUNT];
	struct stress_thread_data threads[STRESS_THREAD_COUNT];
	bool initialized;
};

/* 压力测试统计 */
struct stress_stats {
	u64 total_operations;
	u64 total_errors;
	u64 total_time_ns;
	u64 min_time_ns;
	u64 max_time_ns;
	u64 avg_time_ns;
	u32 vgpu_creations;
	u32 vgpu_deletions;
	u32 mmio_reads;
	u32 mmio_writes;
};

/* 全局测试上下文 */
static struct stress_test_context *test_ctx;

/* 测试设置函数 */
static void stress_test_setup(void)
{
	int i;
	
	TEST_LOG("初始化压力测试环境");
	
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
	test_ctx->config->max_vgpus = STRESS_VGPU_COUNT;
	test_ctx->config->mmio_timeout_ms = 5000; /* 增加超时 */
	test_ctx->config->enable_tracing = false; /* 关闭跟踪以提高性能 */
	test_ctx->config->debug_level = SHIM_DEBUG_ERROR; /* 最低调试级别 */
	strncpy(test_ctx->config->device_name, "stress_test_vgpu", 
		sizeof(test_ctx->config->device_name) - 1);
	
	/* 初始化Mock PCI设备 */
	test_ctx->mock_pci_dev->vendor = 0x10DE; /* NVIDIA */
	test_ctx->mock_pci_dev->device = 0x1234;
	test_ctx->mock_pci_dev->revision = 0xA1;
	test_ctx->mock_pci_dev->subsystem_vendor = 0x10DE;
	test_ctx->mock_pci_dev->subsystem_device = 0x5678;
	
	/* 初始化vGPU ID */
	for (i = 0; i < STRESS_VGPU_COUNT; i++) {
		test_ctx->vgpu_ids[i] = 300 + i;
	}
	
	/* 初始化线程数据 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		test_ctx->threads[i].thread_id = i;
		atomic_set(&test_ctx->threads[i].should_stop, 0);
		atomic_set(&test_ctx->threads[i].operations_completed, 0);
		atomic_set(&test_ctx->threads[i].errors_encountered, 0);
		test_ctx->threads[i].total_time_ns = 0;
		init_completion(&test_ctx->threads[i].completion);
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
static void stress_test_teardown(void)
{
	int i;
	
	TEST_LOG("清理压力测试环境");
	
	if (test_ctx) {
		/* 停止所有线程 */
		for (i = 0; i < STRESS_THREAD_COUNT; i++) {
			atomic_set(&test_ctx->threads[i].should_stop, 1);
			if (test_ctx->threads[i].task) {
				kthread_stop(test_ctx->threads[i].task);
			}
		}
		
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

/* 初始化压力统计 */
static void stress_stats_init(struct stress_stats *stats)
{
	if (!stats)
		return;
	
	memset(stats, 0, sizeof(*stats));
	stats->min_time_ns = ULLONG_MAX;
}

/* 更新压力统计 */
static void stress_stats_update(struct stress_stats *stats, u64 time_ns, bool is_error)
{
	if (!stats)
		return;
	
	stats->total_operations++;
	stats->total_time_ns += time_ns;
	
	if (is_error)
		stats->total_errors++;
	
	if (time_ns < stats->min_time_ns)
		stats->min_time_ns = time_ns;
	
	if (time_ns > stats->max_time_ns)
		stats->max_time_ns = time_ns;
	
	/* 计算平均时间 */
	if (stats->total_operations > 0) {
		stats->avg_time_ns = stats->total_time_ns / stats->total_operations;
	}
}

/* 打印压力统计 */
static void stress_stats_print(const char *test_name, const struct stress_stats *stats)
{
	if (!test_name || !stats)
		return;
	
	pr_info("========== %s 压力测试统计 ==========\n", test_name);
	pr_info("总操作数: %llu\n", stats->total_operations);
	pr_info("总错误数: %llu\n", stats->total_errors);
	pr_info("错误率: %llu.%02llu%%\n", 
		stats->total_errors * 100 / stats->total_operations,
		(stats->total_errors * 10000 / stats->total_operations) % 100);
	pr_info("总时间: %llu ns\n", stats->total_time_ns);
	pr_info("最小时间: %llu ns\n", stats->min_time_ns);
	pr_info("最大时间: %llu ns\n", stats->max_time_ns);
	pr_info("平均时间: %llu ns\n", stats->avg_time_ns);
	pr_info("vGPU创建数: %u\n", stats->vgpu_creations);
	pr_info("vGPU删除数: %u\n", stats->vgpu_deletions);
	pr_info("MMIO读取数: %u\n", stats->mmio_reads);
	pr_info("MMIO写入数: %u\n", stats->mmio_writes);
	pr_info("=====================================\n");
}

/* 压力测试线程函数 - vGPU操作 */
static int stress_vgpu_thread(void *data)
{
	struct stress_thread_data *thread_data = (struct stress_thread_data *)data;
	struct stress_stats stats;
	int i;
	
	stress_stats_init(&stats);
	
	pr_info("启动vGPU压力测试线程 %d\n", thread_data->thread_id);
	
	while (!atomic_read(&thread_data->should_stop) && 
	       atomic_read(&thread_data->operations_completed) < STRESS_OPERATIONS_PER_THREAD) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		u32 vgpu_id = test_ctx->vgpu_ids[thread_data->thread_id % STRESS_VGPU_COUNT];
		struct vgpu_create_params params = {
			.name = "stress_vgpu",
			.bar0_size = 0x1000000,
			.bar1_size = 0x1000,
			.bar2_size = 0x1000,
			.bar3_size = 0x1000,
			.bar4_size = 0x1000,
			.bar5_size = 0x1000,
		};
		int ret;
		bool is_error = false;
		
		/* 随机选择操作类型 */
		if (atomic_read(&thread_data->operations_completed) % 2 == 0) {
			/* 创建vGPU */
			snprintf(params.name, sizeof(params.name), "stress_vgpu_%d_%d", 
				thread_data->thread_id, atomic_read(&thread_data->operations_completed));
			
			start_time = ktime_get();
			ret = shim_core_create_vgpu(test_ctx->core, vgpu_id, &params);
			end_time = ktime_get();
			
			if (ret == 0) {
				stats.vgpu_creations++;
				
				/* 立即删除以避免资源耗尽 */
				ret = shim_core_destroy_vgpu(test_ctx->core, vgpu_id);
				if (ret == 0) {
					stats.vgpu_deletions++;
				} else {
					is_error = true;
				}
			} else {
				is_error = true;
			}
		} else {
			/* 查找vGPU */
			start_time = ktime_get();
			struct shim_vgpu *vgpu = shim_core_find_vgpu(test_ctx->core, vgpu_id);
			end_time = ktime_get();
			
			/* 查找失败不算错误，因为vGPU可能不存在 */
			is_error = false;
		}
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		stress_stats_update(&stats, duration_ns, is_error);
		
		thread_data->total_time_ns += duration_ns;
		atomic_inc(&thread_data->operations_completed);
		
		if (is_error) {
			atomic_inc(&thread_data->errors_encountered);
		}
		
		/* 短暂延迟以避免过度占用CPU */
		usleep_range(10, 50);
	}
	
	pr_info("vGPU压力测试线程 %d 完成，操作数: %d，错误数: %d\n", 
		thread_data->thread_id, 
		atomic_read(&thread_data->operations_completed),
		atomic_read(&thread_data->errors_encountered));
	
	complete(&thread_data->completion);
	return 0;
}

/* 压力测试线程函数 - MMIO操作 */
static int stress_mmio_thread(void *data)
{
	struct stress_thread_data *thread_data = (struct stress_thread_data *)data;
	struct stress_stats stats;
	int i;
	
	stress_stats_init(&stats);
	
	pr_info("启动MMIO压力测试线程 %d\n", thread_data->thread_id);
	
	while (!atomic_read(&thread_data->should_stop) && 
	       atomic_read(&thread_data->operations_completed) < STRESS_OPERATIONS_PER_THREAD) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		u32 offset = test_random_uint(0, STRESS_MMIO_SIZE - sizeof(u32));
		u32 value = test_random_uint(0, UINT_MAX);
		bool trapped;
		int ret;
		bool is_error = false;
		
		/* 随机选择读写操作 */
		if (atomic_read(&thread_data->operations_completed) % 2 == 0) {
			/* MMIO读取 */
			start_time = ktime_get();
			ret = shim_mmio_handle_read(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
			end_time = ktime_get();
			
			if (ret == 0) {
				stats.mmio_reads++;
			} else {
				is_error = true;
			}
		} else {
			/* MMIO写入 */
			start_time = ktime_get();
			ret = shim_mmio_handle_write(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
			end_time = ktime_get();
			
			if (ret == 0) {
				stats.mmio_writes++;
			} else {
				is_error = true;
			}
		}
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		stress_stats_update(&stats, duration_ns, is_error);
		
		thread_data->total_time_ns += duration_ns;
		atomic_inc(&thread_data->operations_completed);
		
		if (is_error) {
			atomic_inc(&thread_data->errors_encountered);
		}
		
		/* 短暂延迟以避免过度占用CPU */
		usleep_range(5, 20);
	}
	
	pr_info("MMIO压力测试线程 %d 完成，操作数: %d，错误数: %d\n", 
		thread_data->thread_id, 
		atomic_read(&thread_data->operations_completed),
		atomic_read(&thread_data->errors_encountered));
	
	complete(&thread_data->completion);
	return 0;
}

/* 测试vGPU创建/删除压力 */
static enum test_result test_vgpu_stress(void)
{
	int ret;
	struct stress_stats combined_stats;
	int i;
	
	TEST_LOG("测试vGPU创建/删除压力");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 初始化统计 */
	stress_stats_init(&combined_stats);
	
	/* 初始化核心 */
	ret = shim_core_init(test_ctx->core, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "核心初始化失败");
	
	/* 启动压力测试线程 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		test_ctx->threads[i].task = kthread_run(stress_vgpu_thread, 
						      &test_ctx->threads[i], 
						      "vgpu_stress_%d", i);
		if (IS_ERR(test_ctx->threads[i].task)) {
			TEST_ERROR("无法启动vGPU压力测试线程 %d", i);
			goto cleanup;
		}
	}
	
	/* 等待测试完成 */
	msleep(STRESS_TEST_DURATION_MS);
	
	/* 停止所有线程 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		atomic_set(&test_ctx->threads[i].should_stop, 1);
	}
	
	/* 等待所有线程完成 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		wait_for_completion(&test_ctx->threads[i].completion);
	}
	
	/* 收集统计信息 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		combined_stats.total_operations += atomic_read(&test_ctx->threads[i].operations_completed);
		combined_stats.total_errors += atomic_read(&test_ctx->threads[i].errors_encountered);
		combined_stats.total_time_ns += test_ctx->threads[i].total_time_ns;
	}
	
	if (combined_stats.total_operations > 0) {
		combined_stats.avg_time_ns = combined_stats.total_time_ns / combined_stats.total_operations;
	}
	
	/* 打印统计信息 */
	stress_stats_print("vGPU压力测试", &combined_stats);
	
	/* 验证压力测试结果 */
	TEST_ASSERT(combined_stats.total_operations > STRESS_OPERATIONS_PER_THREAD * STRESS_THREAD_COUNT / 2, 
		    "完成的操作数过少");
	TEST_ASSERT(combined_stats.total_errors * 100 / combined_stats.total_operations < 5, 
		    "错误率过高");
	
cleanup:
	/* 清理 */
	ret = shim_core_cleanup(test_ctx->core);
	TEST_ASSERT_SUCCESS(ret, "核心清理失败");
	
	return TEST_PASS;
}

/* 测试MMIO访问压力 */
static enum test_result test_mmio_stress(void)
{
	int ret;
	struct stress_stats combined_stats;
	struct mmio_config mmio_config = {
		.base_addr = 0x60000000,
		.size = STRESS_MMIO_SIZE,
		.trap_reads = true,
		.trap_writes = true,
		.log_access = false,
		.max_traps_per_second = 1000000,
	};
	int i;
	
	TEST_LOG("测试MMIO访问压力");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 初始化统计 */
	stress_stats_init(&combined_stats);
	
	/* 初始化MMIO */
	ret = shim_mmio_init(test_ctx->mmio, &mmio_config);
	TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	
	/* 启动压力测试线程 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		test_ctx->threads[i].task = kthread_run(stress_mmio_thread, 
						      &test_ctx->threads[i], 
						      "mmio_stress_%d", i);
		if (IS_ERR(test_ctx->threads[i].task)) {
			TEST_ERROR("无法启动MMIO压力测试线程 %d", i);
			goto cleanup;
		}
	}
	
	/* 等待测试完成 */
	msleep(STRESS_TEST_DURATION_MS);
	
	/* 停止所有线程 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		atomic_set(&test_ctx->threads[i].should_stop, 1);
	}
	
	/* 等待所有线程完成 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		wait_for_completion(&test_ctx->threads[i].completion);
	}
	
	/* 收集统计信息 */
	for (i = 0; i < STRESS_THREAD_COUNT; i++) {
		combined_stats.total_operations += atomic_read(&test_ctx->threads[i].operations_completed);
		combined_stats.total_errors += atomic_read(&test_ctx->threads[i].errors_encountered);
		combined_stats.total_time_ns += test_ctx->threads[i].total_time_ns;
	}
	
	if (combined_stats.total_operations > 0) {
		combined_stats.avg_time_ns = combined_stats.total_time_ns / combined_stats.total_operations;
	}
	
	/* 打印统计信息 */
	stress_stats_print("MMIO压力测试", &combined_stats);
	
	/* 验证压力测试结果 */
	TEST_ASSERT(combined_stats.total_operations > STRESS_OPERATIONS_PER_THREAD * STRESS_THREAD_COUNT / 2, 
		    "完成的操作数过少");
	TEST_ASSERT(combined_stats.total_errors * 100 / combined_stats.total_operations < 1, 
		    "MMIO错误率过高");
	
cleanup:
	/* 清理 */
	ret = shim_mmio_cleanup(test_ctx->mmio);
	TEST_ASSERT_SUCCESS(ret, "MMIO清理失败");
	
	return TEST_PASS;
}

/* 测试内存分配压力 */
static enum test_result test_memory_stress(void)
{
	struct stress_stats stats;
	void **ptrs;
	size_t sizes[] = {64, 256, 1024, 4096, 16384, 65536, 262144, 1048576};
	size_t size_count = ARRAY_SIZE(sizes);
	int i, j;
	
	TEST_LOG("测试内存分配压力");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	
	/* 分配指针数组 */
	ptrs = test_alloc(sizeof(void *) * STRESS_OPERATIONS_PER_THREAD);
	TEST_ASSERT_NOT_NULL(ptrs, "无法分配指针数组");
	
	/* 初始化统计 */
	stress_stats_init(&stats);
	
	/* 执行内存分配压力测试 */
	for (i = 0; i < STRESS_OPERATIONS_PER_THREAD; i++) {
		ktime_t start_time, end_time;
		u64 duration_ns;
		size_t size = sizes[i % size_count];
		bool is_error = false;
		
		/* 测量内存分配时间 */
		start_time = ktime_get();
		ptrs[i] = test_alloc(size);
		end_time = ktime_get();
		
		if (!ptrs[i]) {
			is_error = true;
		}
		
		duration_ns = ktime_to_ns(ktime_sub(end_time, start_time));
		stress_stats_update(&stats, duration_ns, is_error);
		
		/* 随机释放一些内存以避免内存耗尽 */
		if (i > 100 && test_random_uint(0, 9) < 3) {
			int idx = test_random_uint(0, i - 1);
			if (ptrs[idx]) {
				test_free(ptrs[idx]);
				ptrs[idx] = NULL;
			}
		}
		
		/* 短暂延迟 */
		usleep_range(1, 5);
	}
	
	/* 释放所有剩余内存 */
	for (j = 0; j < STRESS_OPERATIONS_PER_THREAD; j++) {
		if (ptrs[j]) {
			test_free(ptrs[j]);
			ptrs[j] = NULL;
		}
	}
	
	/* 打印统计信息 */
	stress_stats_print("内存分配压力测试", &stats);
	
	/* 验证压力测试结果 */
	TEST_ASSERT(stats.total_errors * 100 / stats.total_operations < 10, 
		    "内存分配错误率过高");
	
	/* 清理 */
	test_free(ptrs);
	
	return TEST_PASS;
}

/* 压力测试用例数组 */
static struct test_case stress_test_cases[] = {
	TEST_CASE_DEFINE("vgpu_stress", test_vgpu_stress, 
		"测试vGPU创建/删除压力", stress_test_setup, stress_test_teardown),
	TEST_CASE_DEFINE("mmio_stress", test_mmio_stress, 
		"测试MMIO访问压力", stress_test_setup, stress_test_teardown),
	TEST_CASE_DEFINE("memory_stress", test_memory_stress, 
		"测试内存分配压力", stress_test_setup, stress_test_teardown),
};

/* 压力测试套件 */
TEST_SUITE_DEFINE(stress_test_suite, stress_test_cases);

/* 模块初始化 */
static int __init stress_test_init(void)
{
	enum test_result result;
	
	pr_info("========== 开始压力测试 ==========\n");
	
	result = test_suite_run(&stress_test_suite);
	
	if (result == TEST_PASS) {
		pr_info("========== 压力测试全部通过 ==========\n");
		return 0;
	} else {
		pr_err("========== 压力测试失败 ==========\n");
		return -1;
	}
}

/* 模块清理 */
static void __exit stress_test_exit(void)
{
	pr_info("========== 压力测试结束 ==========\n");
}

module_init(stress_test_init);
module_exit(stress_test_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("VGPU Shim Team");
MODULE_DESCRIPTION("VGPU Shim压力测试");
MODULE_VERSION("1.0");