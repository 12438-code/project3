/* SPDX-License-Identifier: GPL-2.0 */
/*
 * VGPU Shim测试框架头文件
 * 
 * 提供统一的测试接口和断言宏
 * 支持KUnit内核测试框架
 */

#ifndef _TEST_FRAMEWORK_H
#define _TEST_FRAMEWORK_H

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/delay.h>
#include <linux/random.h>
#include <linux/ktime.h>
#include <kunit/test.h>

/* 测试结果状态 */
enum test_result {
	TEST_PASS = 0,
	TEST_FAIL = 1,
	TEST_SKIP = 2,
	TEST_ERROR = 3
};

/* 测试统计信息 */
struct test_stats {
	unsigned int total;
	unsigned int passed;
	unsigned int failed;
	unsigned int skipped;
	unsigned int errors;
	ktime_t start_time;
	ktime_t end_time;
};

/* 测试用例结构 */
struct test_case {
	const char *name;
	enum test_result (*test_func)(void);
	const char *description;
	void (*setup)(void);
	void (*teardown)(void);
};

/* 测试套件结构 */
struct test_suite {
	const char *name;
	struct test_case *test_cases;
	unsigned int num_cases;
	struct test_stats stats;
};

/* 断言宏定义 */
#define TEST_ASSERT(condition, message, ...) \
	do { \
		if (!(condition)) { \
			pr_err("ASSERTION FAILED: %s:%d: " message "\n", \
			       __func__, __LINE__, ##__VA_ARGS__); \
			return TEST_FAIL; \
		} \
	} while (0)

#define TEST_ASSERT_EQ(expected, actual, message, ...) \
	TEST_ASSERT((expected) == (actual), \
		    "Expected %d, got %d. " message, \
		    expected, actual, ##__VA_ARGS__)

#define TEST_ASSERT_NE(expected, actual, message, ...) \
	TEST_ASSERT((expected) != (actual), \
		    "Expected not %d, got %d. " message, \
		    expected, actual, ##__VA_ARGS__)

#define TEST_ASSERT_NULL(ptr, message, ...) \
	TEST_ASSERT((ptr) == NULL, \
		    "Expected NULL, got %p. " message, \
		    ptr, ##__VA_ARGS__)

#define TEST_ASSERT_NOT_NULL(ptr, message, ...) \
	TEST_ASSERT((ptr) != NULL, \
		    "Expected non-NULL, got NULL. " message, \
		    ##__VA_ARGS__)

#define TEST_ASSERT_SUCCESS(ret, message, ...) \
	TEST_ASSERT((ret) == 0, \
		    "Expected success (0), got %d. " message, \
		    ret, ##__VA_ARGS__)

#define TEST_ASSERT_FAIL(ret, message, ...) \
	TEST_ASSERT((ret) != 0, \
		    "Expected failure, got success (0). " message, \
		    ##__VA_ARGS__)

/* 内存测试断言 */
#define TEST_ASSERT_MEM_EQ(expected, actual, size, message, ...) \
	do { \
		if (memcmp(expected, actual, size) != 0) { \
			pr_err("MEMORY ASSERTION FAILED: %s:%d: " message "\n", \
			       __func__, __LINE__, ##__VA_ARGS__); \
			return TEST_FAIL; \
		} \
	} while (0)

/* 性能测试断言 */
#define TEST_ASSERT_PERFORMANCE(duration_ns, max_ns, message, ...) \
	TEST_ASSERT(duration_ns <= max_ns, \
		    "Performance test exceeded threshold: %llu ns > %llu ns. " message, \
		    (unsigned long long)duration_ns, (unsigned long long)max_ns, \
		    ##__VA_ARGS__)

/* 测试日志宏 */
#define TEST_LOG(message, ...) \
	pr_info("TEST: %s:%d: " message "\n", __func__, __LINE__, ##__VA_ARGS__)

#define TEST_WARN(message, ...) \
	pr_warn("TEST WARNING: %s:%d: " message "\n", __func__, __LINE__, ##__VA_ARGS__)

#define TEST_ERROR(message, ...) \
	pr_err("TEST ERROR: %s:%d: " message "\n", __func__, __LINE__, ##__VA_ARGS__)

/* 测试框架函数声明 */
void test_stats_init(struct test_stats *stats);
void test_stats_update(struct test_stats *stats, enum test_result result);
void test_stats_print(const struct test_stats *stats);

enum test_result test_suite_run(struct test_suite *suite);
enum test_result test_case_run(const struct test_case *test_case);

/* 测试工具函数声明 */
void *test_alloc(size_t size);
void test_free(const void *ptr);
void *test_alloc_zero(size_t size);
void *test_alloc_random(size_t size);

/* 性能测试工具 */
ktime_t test_measure_time(void (*func)(void));
unsigned long long test_measure_cycles(void (*func)(void));

/* 延迟和等待函数 */
void test_delay_ms(unsigned int ms);
void test_delay_us(unsigned int us);

/* 随机数生成 */
unsigned int test_random_uint(unsigned int min, unsigned int max);
unsigned long test_random_ulong(unsigned long min, unsigned long max);

/* 内核模块测试辅助函数 */
int test_load_module(const char *module_name);
int test_unload_module(const char *module_name);
bool test_module_loaded(const char *module_name);

/* 文件系统测试辅助函数 */
bool test_file_exists(const char *path);
ssize_t test_file_size(const char *path);
int test_read_file(const char *path, void *buffer, size_t size);
int test_write_file(const char *path, const void *buffer, size_t size);

/* PCI设备测试辅助函数 */
bool test_pci_device_exists(u16 vendor_id, u16 device_id);
int test_pci_read_config(u16 vendor_id, u16 device_id, int offset, u32 *value);

/* 内存映射I/O测试辅助函数 */
void __iomem *test_ioremap(phys_addr_t phys_addr, size_t size);
void test_iounmap(void __iomem *addr);
u32 test_ioread32(const void __iomem *addr);
void test_iowrite32(u32 value, void __iomem *addr);

/* KUnit集成宏 */
#ifdef CONFIG_KUNIT
#define KUNIT_CASE_STRUCT(name, test_func) \
	{ .name = #name, .test_func = test_func, .description = #name }

#define KUNIT_ASSERT_TEST(test, condition) \
	KUNIT_ASSERT_TRUE(test, condition)

#define KUNIT_EXPECT_TEST(test, condition) \
	KUNIT_EXPECT_TRUE(test, condition)
#endif

/* 测试套件注册宏 */
#define TEST_SUITE_DEFINE(suite_name, cases_array) \
	struct test_suite suite_name = { \
		.name = #suite_name, \
		.test_cases = cases_array, \
		.num_cases = ARRAY_SIZE(cases_array), \
	}

/* 测试用例注册宏 */
#define TEST_CASE_DEFINE(name, func, desc, setup_func, teardown_func) \
	{ \
		.name = name, \
		.test_func = func, \
		.description = desc, \
		.setup = setup_func, \
		.teardown = teardown_func, \
	}

#endif /* _TEST_FRAMEWORK_H */