// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU Shim MMIO拦截单元测试
 * 
 * 测试MMIO拦截和处理功能
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/io.h>
#include <linux/ktime.h>

#include "../../include/hal_interface.h"
#include "../../src/mmio/shim_mmio.h"
#include "../test_framework.h"

/* 测试数据结构 */
struct mmio_test_context {
	struct shim_mmio *mmio;
	struct mmio_config *config;
	void __iomem *test_mmio_area;
	phys_addr_t test_phys_addr;
	size_t test_size;
	bool initialized;
};

/* 全局测试上下文 */
static struct mmio_test_context *test_ctx;

/* 测试设置函数 */
static void mmio_test_setup(void)
{
	TEST_LOG("初始化MMIO测试环境");
	
	test_ctx = test_alloc_zero(sizeof(*test_ctx));
	if (!test_ctx) {
		TEST_ERROR("无法分配测试上下文");
		return;
	}
	
	/* 分配MMIO对象 */
	test_ctx->mmio = test_alloc_zero(sizeof(*test_ctx->mmio));
	if (!test_ctx->mmio) {
		TEST_ERROR("无法分配MMIO对象");
		test_free(test_ctx);
		test_ctx = NULL;
		return;
	}
	
	/* 分配配置对象 */
	test_ctx->config = test_alloc_zero(sizeof(*test_ctx->config));
	if (!test_ctx->config) {
		TEST_ERROR("无法分配配置对象");
		test_free(test_ctx->mmio);
		test_free(test_ctx);
		test_ctx = NULL;
		return;
	}
	
	/* 设置测试MMIO区域 */
	test_ctx->test_phys_addr = 0x10000000;
	test_ctx->test_size = 0x100000; /* 1MB */
	test_ctx->test_mmio_area = test_ioremap(test_ctx->test_phys_addr, test_ctx->test_size);
	if (!test_ctx->test_mmio_area) {
		TEST_WARN("无法映射测试MMIO区域，使用虚拟区域");
		test_ctx->test_mmio_area = test_alloc(test_ctx->test_size);
		if (!test_ctx->test_mmio_area) {
			TEST_ERROR("无法分配虚拟MMIO区域");
			test_free(test_ctx->config);
			test_free(test_ctx->mmio);
			test_free(test_ctx);
			test_ctx = NULL;
			return;
		}
	}
	
	/* 初始化配置 */
	test_ctx->config->base_addr = test_ctx->test_phys_addr;
	test_ctx->config->size = test_ctx->test_size;
	test_ctx->config->trap_reads = true;
	test_ctx->config->trap_writes = true;
	test_ctx->config->log_access = true;
	test_ctx->config->max_traps_per_second = 1000;
	
	test_ctx->initialized = true;
}

/* 测试清理函数 */
static void mmio_test_teardown(void)
{
	TEST_LOG("清理MMIO测试环境");
	
	if (test_ctx) {
		if (test_ctx->test_mmio_area) {
			if (test_ctx->test_phys_addr != 0) {
				test_iounmap(test_ctx->test_mmio_area);
			} else {
				test_free(test_ctx->test_mmio_area);
			}
		}
		if (test_ctx->config)
			test_free(test_ctx->config);
		if (test_ctx->mmio)
			test_free(test_ctx->mmio);
		test_free(test_ctx);
		test_ctx = NULL;
	}
}

/* 测试MMIO初始化 */
static enum test_result test_mmio_init(void)
{
	int ret;
	
	TEST_LOG("测试MMIO初始化");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->config, "配置对象未初始化");
	
	/* 测试MMIO初始化 */
	ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
	TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	
	/* 验证初始化状态 */
	TEST_ASSERT(test_ctx->mmio->initialized, "MMIO未正确初始化");
	TEST_ASSERT(test_ctx->mmio->config == test_ctx->config, "配置指针不正确");
	TEST_ASSERT_EQ(test_ctx->mmio->base_addr, test_ctx->test_phys_addr, "基地址不匹配");
	TEST_ASSERT_EQ(test_ctx->mmio->size, test_ctx->test_size, "大小不匹配");
	TEST_ASSERT(test_ctx->mmio->trap_reads, "读取拦截未启用");
	TEST_ASSERT(test_ctx->mmio->trap_writes, "写入拦截未启用");
	TEST_ASSERT(test_ctx->mmio->log_access, "访问日志未启用");
	
	return TEST_PASS;
}

/* 测试MMIO清理 */
static enum test_result test_mmio_cleanup(void)
{
	int ret;
	
	TEST_LOG("测试MMIO清理");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	
	/* 确保MMIO已初始化 */
	if (!test_ctx->mmio->initialized) {
		ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	}
	
	/* 测试MMIO清理 */
	ret = shim_mmio_cleanup(test_ctx->mmio);
	TEST_ASSERT_SUCCESS(ret, "MMIO清理失败");
	
	/* 验证清理状态 */
	TEST_ASSERT(!test_ctx->mmio->initialized, "MMIO未正确清理");
	TEST_ASSERT_NULL(test_ctx->mmio->config, "配置指针未清理");
	TEST_ASSERT_EQ(test_ctx->mmio->base_addr, 0, "基地址未清理");
	TEST_ASSERT_EQ(test_ctx->mmio->size, 0, "大小未清理");
	
	return TEST_PASS;
}

/* 测试MMIO读取拦截 */
static enum test_result test_mmio_read_trap(void)
{
	int ret;
	u32 offset = 0x100;
	u32 value;
	bool trapped;
	u64 access_count;
	
	TEST_LOG("测试MMIO读取拦截");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	
	/* 确保MMIO已初始化 */
	if (!test_ctx->mmio->initialized) {
		ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	}
	
	/* 获取初始访问计数 */
	access_count = test_ctx->mmio->read_count;
	
	/* 测试MMIO读取拦截 */
	ret = shim_mmio_handle_read(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
	TEST_ASSERT_SUCCESS(ret, "MMIO读取处理失败");
	TEST_ASSERT(trapped, "读取未被拦截");
	TEST_ASSERT(value != 0, "读取值为0，可能未正确处理");
	
	/* 验证访问计数增加 */
	TEST_ASSERT_EQ(test_ctx->mmio->read_count, access_count + 1, "读取计数未增加");
	
	/* 测试不同大小的读取 */
	u8 value8;
	ret = shim_mmio_handle_read(test_ctx->mmio, offset + 4, sizeof(value8), &value8, &trapped);
	TEST_ASSERT_SUCCESS(ret, "8位读取处理失败");
	TEST_ASSERT(trapped, "8位读取未被拦截");
	
	u16 value16;
	ret = shim_mmio_handle_read(test_ctx->mmio, offset + 8, sizeof(value16), &value16, &trapped);
	TEST_ASSERT_SUCCESS(ret, "16位读取处理失败");
	TEST_ASSERT(trapped, "16位读取未被拦截");
	
	u64 value64;
	ret = shim_mmio_handle_read(test_ctx->mmio, offset + 16, sizeof(value64), &value64, &trapped);
	TEST_ASSERT_SUCCESS(ret, "64位读取处理失败");
	TEST_ASSERT(trapped, "64位读取未被拦截");
	
	return TEST_PASS;
}

/* 测试MMIO写入拦截 */
static enum test_result test_mmio_write_trap(void)
{
	int ret;
	u32 offset = 0x200;
	u32 value = 0x12345678;
	bool trapped;
	u64 access_count;
	
	TEST_LOG("测试MMIO写入拦截");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	
	/* 确保MMIO已初始化 */
	if (!test_ctx->mmio->initialized) {
		ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	}
	
	/* 获取初始访问计数 */
	access_count = test_ctx->mmio->write_count;
	
	/* 测试MMIO写入拦截 */
	ret = shim_mmio_handle_write(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
	TEST_ASSERT_SUCCESS(ret, "MMIO写入处理失败");
	TEST_ASSERT(trapped, "写入未被拦截");
	
	/* 验证访问计数增加 */
	TEST_ASSERT_EQ(test_ctx->mmio->write_count, access_count + 1, "写入计数未增加");
	
	/* 测试不同大小的写入 */
	u8 value8 = 0xAB;
	ret = shim_mmio_handle_write(test_ctx->mmio, offset + 4, sizeof(value8), &value8, &trapped);
	TEST_ASSERT_SUCCESS(ret, "8位写入处理失败");
	TEST_ASSERT(trapped, "8位写入未被拦截");
	
	u16 value16 = 0xCDEF;
	ret = shim_mmio_handle_write(test_ctx->mmio, offset + 8, sizeof(value16), &value16, &trapped);
	TEST_ASSERT_SUCCESS(ret, "16位写入处理失败");
	TEST_ASSERT(trapped, "16位写入未被拦截");
	
	u64 value64 = 0x1122334455667788ULL;
	ret = shim_mmio_handle_write(test_ctx->mmio, offset + 16, sizeof(value64), &value64, &trapped);
	TEST_ASSERT_SUCCESS(ret, "64位写入处理失败");
	TEST_ASSERT(trapped, "64位写入未被拦截");
	
	return TEST_PASS;
}

/* 测试MMIO访问日志 */
static enum test_result test_mmio_access_log(void)
{
	int ret;
	u32 offset = 0x300;
	u32 value = 0xABCDEF12;
	bool trapped;
	struct mmio_access_log *log;
	size_t log_count;
	
	TEST_LOG("测试MMIO访问日志");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	
	/* 确保MMIO已初始化 */
	if (!test_ctx->mmio->initialized) {
		ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	}
	
	/* 获取初始日志数量 */
	log_count = test_ctx->mmio->log_count;
	
	/* 执行一些MMIO访问 */
	ret = shim_mmio_handle_read(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
	TEST_ASSERT_SUCCESS(ret, "MMIO读取处理失败");
	
	ret = shim_mmio_handle_write(test_ctx->mmio, offset + 4, sizeof(value), &value, &trapped);
	TEST_ASSERT_SUCCESS(ret, "MMIO写入处理失败");
	
	/* 验证日志记录 */
	TEST_ASSERT_EQ(test_ctx->mmio->log_count, log_count + 2, "日志计数不正确");
	
	/* 检查日志内容 */
	if (test_ctx->mmio->log_count >= 2) {
		/* 检查读取日志 */
		log = &test_ctx->mmio->access_log[log_count];
		TEST_ASSERT_EQ(log->type, MMIO_ACCESS_READ, "日志类型不正确");
		TEST_ASSERT_EQ(log->offset, offset, "日志偏移不正确");
		TEST_ASSERT_EQ(log->size, sizeof(value), "日志大小不正确");
		TEST_ASSERT_EQ(log->value.u32, value, "日志值不正确");
		
		/* 检查写入日志 */
		log = &test_ctx->mmio->access_log[log_count + 1];
		TEST_ASSERT_EQ(log->type, MMIO_ACCESS_WRITE, "日志类型不正确");
		TEST_ASSERT_EQ(log->offset, offset + 4, "日志偏移不正确");
		TEST_ASSERT_EQ(log->size, sizeof(value), "日志大小不正确");
		TEST_ASSERT_EQ(log->value.u32, value, "日志值不正确");
	}
	
	return TEST_PASS;
}

/* 测试MMIO区域管理 */
static enum test_result test_mmio_region_management(void)
{
	int ret;
	u32 region_id = 1;
	struct mmio_region region = {
		.start_offset = 0x1000,
		.size = 0x1000,
		.type = MMIO_REGION_REGISTER,
		.access = MMIO_ACCESS_RW,
		.handler = NULL,
	};
	struct mmio_region *found_region;
	
	TEST_LOG("测试MMIO区域管理");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	
	/* 确保MMIO已初始化 */
	if (!test_ctx->mmio->initialized) {
		ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	}
	
	/* 测试添加MMIO区域 */
	ret = shim_mmio_add_region(test_ctx->mmio, region_id, &region);
	TEST_ASSERT_SUCCESS(ret, "添加MMIO区域失败");
	
	/* 验证区域已添加 */
	TEST_ASSERT_EQ(test_ctx->mmio->region_count, 1, "区域计数不正确");
	
	/* 测试查找MMIO区域 */
	found_region = shim_mmio_find_region(test_ctx->mmio, 0x1500);
	TEST_ASSERT_NOT_NULL(found_region, "找不到MMIO区域");
	TEST_ASSERT_EQ(found_region->start_offset, 0x1000, "区域起始偏移不匹配");
	TEST_ASSERT_EQ(found_region->size, 0x1000, "区域大小不匹配");
	TEST_ASSERT_EQ(found_region->type, MMIO_REGION_REGISTER, "区域类型不匹配");
	
	/* 测试查找不存在的区域 */
	found_region = shim_mmio_find_region(test_ctx->mmio, 0x5000);
	TEST_ASSERT_NULL(found_region, "不应该找到不存在的区域");
	
	/* 测试删除MMIO区域 */
	ret = shim_mmio_remove_region(test_ctx->mmio, region_id);
	TEST_ASSERT_SUCCESS(ret, "删除MMIO区域失败");
	
	/* 验证区域已删除 */
	TEST_ASSERT_EQ(test_ctx->mmio->region_count, 0, "区域计数不正确");
	found_region = shim_mmio_find_region(test_ctx->mmio, 0x1500);
	TEST_ASSERT_NULL(found_region, "区域应该已被删除");
	
	return TEST_PASS;
}

/* 测试MMIO性能统计 */
static enum test_result test_mmio_performance_stats(void)
{
	int ret;
	struct mmio_stats stats;
	u32 offset = 0x400;
	u32 value = 0x12345678;
	bool trapped;
	int i;
	
	TEST_LOG("测试MMIO性能统计");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	
	/* 确保MMIO已初始化 */
	if (!test_ctx->mmio->initialized) {
		ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	}
	
	/* 获取初始统计信息 */
	ret = shim_mmio_get_stats(test_ctx->mmio, &stats);
	TEST_ASSERT_SUCCESS(ret, "获取统计信息失败");
	TEST_ASSERT_EQ(stats.total_reads, 0, "初始读取计数应该为0");
	TEST_ASSERT_EQ(stats.total_writes, 0, "初始写入计数应该为0");
	TEST_ASSERT_EQ(stats.total_traps, 0, "初始拦截计数应该为0");
	
	/* 执行多次MMIO访问 */
	for (i = 0; i < 100; i++) {
		ret = shim_mmio_handle_read(test_ctx->mmio, offset + i * 4, sizeof(value), &value, &trapped);
		TEST_ASSERT_SUCCESS(ret, "MMIO读取处理失败: %d", i);
		
		ret = shim_mmio_handle_write(test_ctx->mmio, offset + i * 4 + 400, sizeof(value), &value, &trapped);
		TEST_ASSERT_SUCCESS(ret, "MMIO写入处理失败: %d", i);
	}
	
	/* 获取更新后的统计信息 */
	ret = shim_mmio_get_stats(test_ctx->mmio, &stats);
	TEST_ASSERT_SUCCESS(ret, "获取统计信息失败");
	TEST_ASSERT_EQ(stats.total_reads, 100, "读取计数不正确");
	TEST_ASSERT_EQ(stats.total_writes, 100, "写入计数不正确");
	TEST_ASSERT_EQ(stats.total_traps, 200, "拦截计数不正确");
	TEST_ASSERT(stats.avg_read_time_ns > 0, "平均读取时间应该大于0");
	TEST_ASSERT(stats.avg_write_time_ns > 0, "平均写入时间应该大于0");
	
	return TEST_PASS;
}

/* 测试MMIO访问限制 */
static enum test_result test_mmio_access_limits(void)
{
	int ret;
	u32 offset = 0x500;
	u32 value = 0x12345678;
	bool trapped;
	int i;
	
	TEST_LOG("测试MMIO访问限制");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	
	/* 设置访问限制 */
	test_ctx->config->max_traps_per_second = 10;
	
	/* 确保MMIO已初始化 */
	if (!test_ctx->mmio->initialized) {
		ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	}
	
	/* 执行超过限制的MMIO访问 */
	for (i = 0; i < 20; i++) {
		ret = shim_mmio_handle_read(test_ctx->mmio, offset, sizeof(value), &value, &trapped);
		if (i < 10) {
			TEST_ASSERT_SUCCESS(ret, "MMIO读取处理失败: %d", i);
			TEST_ASSERT(trapped, "读取应该被拦截: %d", i);
		} else {
			/* 超过限制后应该被拒绝或忽略 */
			if (ret == 0) {
				TEST_ASSERT(!trapped, "超过限制后读取不应该被拦截: %d", i);
			}
		}
	}
	
	/* 验证访问限制生效 */
	TEST_ASSERT(test_ctx->mmio->rate_limited, "访问限制应该生效");
	
	return TEST_PASS;
}

/* 测试错误处理 - 无效参数 */
static enum test_result test_mmio_error_handling(void)
{
	int ret;
	u32 value;
	bool trapped;
	struct mmio_stats stats;
	
	TEST_LOG("测试MMIO错误处理");
	
	/* 测试NULL MMIO对象 */
	ret = shim_mmio_init(NULL, NULL);
	TEST_ASSERT_FAIL(ret, "NULL MMIO对象应该返回错误");
	
	ret = shim_mmio_cleanup(NULL);
	TEST_ASSERT_FAIL(ret, "NULL MMIO对象应该返回错误");
	
	ret = shim_mmio_handle_read(NULL, 0, 0, NULL, NULL);
	TEST_ASSERT_FAIL(ret, "NULL MMIO对象应该返回错误");
	
	ret = shim_mmio_handle_write(NULL, 0, 0, NULL, NULL);
	TEST_ASSERT_FAIL(ret, "NULL MMIO对象应该返回错误");
	
	/* 测试无效偏移 */
	if (test_ctx && test_ctx->mmio && test_ctx->mmio->initialized) {
		ret = shim_mmio_handle_read(test_ctx->mmio, test_ctx->test_size + 1, sizeof(value), &value, &trapped);
		TEST_ASSERT_FAIL(ret, "无效偏移应该返回错误");
		
		ret = shim_mmio_handle_write(test_ctx->mmio, test_ctx->test_size + 1, sizeof(value), &value, &trapped);
		TEST_ASSERT_FAIL(ret, "无效偏移应该返回错误");
	}
	
	/* 测试无效大小 */
	if (test_ctx && test_ctx->mmio && test_ctx->mmio->initialized) {
		ret = shim_mmio_handle_read(test_ctx->mmio, 0, 0, &value, &trapped);
		TEST_ASSERT_FAIL(ret, "无效大小应该返回错误");
		
		ret = shim_mmio_handle_read(test_ctx->mmio, 0, 16, &value, &trapped);
		TEST_ASSERT_FAIL(ret, "过大大小应该返回错误");
	}
	
	/* 测试NULL值指针 */
	if (test_ctx && test_ctx->mmio && test_ctx->mmio->initialized) {
		ret = shim_mmio_handle_read(test_ctx->mmio, 0, sizeof(value), NULL, &trapped);
		TEST_ASSERT_FAIL(ret, "NULL值指针应该返回错误");
		
		ret = shim_mmio_handle_write(test_ctx->mmio, 0, sizeof(value), NULL, &trapped);
		TEST_ASSERT_FAIL(ret, "NULL值指针应该返回错误");
		
		ret = shim_mmio_get_stats(test_ctx->mmio, NULL);
		TEST_ASSERT_FAIL(ret, "NULL统计指针应该返回错误");
	}
	
	return TEST_PASS;
}

/* 测试并发访问 */
static enum test_result test_mmio_concurrent_access(void)
{
	int ret;
	u32 offsets[10];
	u32 values[10];
	bool trapped;
	int i;
	
	TEST_LOG("测试MMIO并发访问");
	
	TEST_ASSERT_NOT_NULL(test_ctx, "测试上下文未初始化");
	TEST_ASSERT_NOT_NULL(test_ctx->mmio, "MMIO对象未初始化");
	
	/* 确保MMIO已初始化 */
	if (!test_ctx->mmio->initialized) {
		ret = shim_mmio_init(test_ctx->mmio, test_ctx->config);
		TEST_ASSERT_SUCCESS(ret, "MMIO初始化失败");
	}
	
	/* 准备测试数据 */
	for (i = 0; i < 10; i++) {
		offsets[i] = 0x600 + i * 4;
		values[i] = 0x10000000 + i;
	}
	
	/* 执行并发读取 */
	for (i = 0; i < 10; i++) {
		ret = shim_mmio_handle_read(test_ctx->mmio, offsets[i], sizeof(values[i]), &values[i], &trapped);
		TEST_ASSERT_SUCCESS(ret, "并发读取失败: %d", i);
		TEST_ASSERT(trapped, "并发读取未被拦截: %d", i);
	}
	
	/* 执行并发写入 */
	for (i = 0; i < 10; i++) {
		ret = shim_mmio_handle_write(test_ctx->mmio, offsets[i], sizeof(values[i]), &values[i], &trapped);
		TEST_ASSERT_SUCCESS(ret, "并发写入失败: %d", i);
		TEST_ASSERT(trapped, "并发写入未被拦截: %d", i);
	}
	
	/* 验证访问计数 */
	TEST_ASSERT_EQ(test_ctx->mmio->read_count, 10, "并发读取计数不正确");
	TEST_ASSERT_EQ(test_ctx->mmio->write_count, 10, "并发写入计数不正确");
	
	return TEST_PASS;
}

/* MMIO测试用例数组 */
static struct test_case mmio_test_cases[] = {
	TEST_CASE_DEFINE("mmio_init", test_mmio_init, 
		"测试MMIO初始化功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_cleanup", test_mmio_cleanup, 
		"测试MMIO清理功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_read_trap", test_mmio_read_trap, 
		"测试MMIO读取拦截功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_write_trap", test_mmio_write_trap, 
		"测试MMIO写入拦截功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_access_log", test_mmio_access_log, 
		"测试MMIO访问日志功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_region_management", test_mmio_region_management, 
		"测试MMIO区域管理功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_performance_stats", test_mmio_performance_stats, 
		"测试MMIO性能统计功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_access_limits", test_mmio_access_limits, 
		"测试MMIO访问限制功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_error_handling", test_mmio_error_handling, 
		"测试MMIO错误处理功能", mmio_test_setup, mmio_test_teardown),
	TEST_CASE_DEFINE("mmio_concurrent_access", test_mmio_concurrent_access, 
		"测试MMIO并发访问功能", mmio_test_setup, mmio_test_teardown),
};

/* MMIO测试套件 */
TEST_SUITE_DEFINE(mmio_test_suite, mmio_test_cases);

/* 模块初始化 */
static int __init mmio_test_init(void)
{
	enum test_result result;
	
	pr_info("========== 开始MMIO拦截单元测试 ==========\n");
	
	result = test_suite_run(&mmio_test_suite);
	
	if (result == TEST_PASS) {
		pr_info("========== MMIO拦截单元测试全部通过 ==========\n");
		return 0;
	} else {
		pr_err("========== MMIO拦截单元测试失败 ==========\n");
		return -1;
	}
}

/* 模块清理 */
static void __exit mmio_test_exit(void)
{
	pr_info("========== MMIO拦截单元测试结束 ==========\n");
}

module_init(mmio_test_init);
module_exit(mmio_test_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("VGPU Shim Team");
MODULE_DESCRIPTION("MMIO拦截单元测试");
MODULE_VERSION("1.0");