/**
 * @file hal_common.c
 * @brief vGPU-Shim-Mdev HAL通用功能实现
 * 
 * 本文件实现了vGPU-Shim-Mdev项目的HAL通用功能，
 * 提供HAL层的初始化和管理接口。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include "../../include/hal_interface.h"

/* 日志宏定义 */
#define HAL_DEBUG(fmt, ...)   pr_debug("[HAL] " fmt, ##__VA_ARGS__)
#define HAL_INFO(fmt, ...)    pr_info("[HAL] " fmt, ##__VA_ARGS__)
#define HAL_WARN(fmt, ...)    pr_warn("[HAL] " fmt, ##__VA_ARGS__)
#define HAL_ERROR(fmt, ...)   pr_err("[HAL] " fmt, ##__VA_ARGS__)

/* 全局HAL状态 */
static struct hal_state g_hal_state;
static DEFINE_MUTEX(g_hal_lock);
static bool g_hal_initialized = false;

/* --- HAL管理接口实现 --- */

int hal_init(enum hal_mode mode)
{
    int ret = 0;
    
    HAL_INFO("Initializing HAL in %s mode\n", mode == HAL_MODE_MOCK ? "Mock" : "Real");
    
    mutex_lock(&g_hal_lock);
    
    if (g_hal_initialized) {
        HAL_WARN("HAL already initialized\n");
        mutex_unlock(&g_hal_lock);
        return 0;
    }
    
    /* 初始化HAL状态 */
    memset(&g_hal_state, 0, sizeof(g_hal_state));
    g_hal_state.current_mode = mode;
    g_hal_state.version = "1.0";
    g_hal_state.vendor_name = mode == HAL_MODE_MOCK ? "Mock Vendor" : "Real Vendor";
    g_hal_state.supported_features = 0xFFFFFFFF; /* 支持所有功能 */
    
    /* 根据模式初始化具体的HAL实现 */
    if (mode == HAL_MODE_MOCK) {
        /* Mock模式不需要额外的初始化 */
        HAL_INFO("Mock HAL initialized\n");
    } else {
        /* Real模式的初始化将在Phase 2实现 */
        HAL_ERROR("Real HAL mode not yet implemented\n");
        ret = -ENOTSUPP;
        goto out_unlock;
    }
    
    g_hal_initialized = true;
    
    HAL_INFO("HAL initialized successfully: version=%s, vendor=%s\n",
             g_hal_state.version, g_hal_state.vendor_name);
    
out_unlock:
    mutex_unlock(&g_hal_lock);
    return ret;
}

void hal_cleanup(void)
{
    HAL_INFO("Cleaning up HAL\n");
    
    mutex_lock(&g_hal_lock);
    
    if (!g_hal_initialized) {
        mutex_unlock(&g_hal_lock);
        return;
    }
    
    /* 清理HAL状态 */
    memset(&g_hal_state, 0, sizeof(g_hal_state));
    g_hal_initialized = false;
    
    mutex_unlock(&g_hal_lock);
    
    HAL_INFO("HAL cleaned up successfully\n");
}

const struct hal_state *hal_get_state(void)
{
    if (!g_hal_initialized) {
        HAL_ERROR("HAL not initialized\n");
        return NULL;
    }
    
    return &g_hal_state;
}

int hal_switch_mode(enum hal_mode mode)
{
    int ret = 0;
    
    HAL_INFO("Switching HAL mode to %s\n", mode == HAL_MODE_MOCK ? "Mock" : "Real");
    
    mutex_lock(&g_hal_lock);
    
    if (!g_hal_initialized) {
        HAL_ERROR("HAL not initialized\n");
        ret = -EINVAL;
        goto out_unlock;
    }
    
    if (g_hal_state.current_mode == mode) {
        HAL_WARN("HAL already in %s mode\n", mode == HAL_MODE_MOCK ? "Mock" : "Real");
        goto out_unlock;
    }
    
    /* 清理当前模式 */
    hal_cleanup();
    
    /* 重新初始化为新模式 */
    ret = hal_init(mode);
    if (ret) {
        HAL_ERROR("Failed to switch HAL mode: %d\n", ret);
        goto out_unlock;
    }
    
    HAL_INFO("HAL mode switched successfully\n");
    
out_unlock:
    mutex_unlock(&g_hal_lock);
    return ret;
}

/* --- 调试和诊断接口实现 --- */

int hal_get_stats(struct hal_stats *stats)
{
    if (!stats) {
        HAL_ERROR("Invalid stats pointer\n");
        return -EINVAL;
    }
    
    if (!g_hal_initialized) {
        HAL_ERROR("HAL not initialized\n");
        return -EINVAL;
    }
    
    mutex_lock(&g_hal_lock);
    
    /* 返回当前统计信息 */
    stats->total_gem_allocations = 0;
    stats->total_context_creations = 0;
    stats->total_job_submissions = 0;
    stats->total_display_operations = 0;
    stats->allocated_memory_bytes = 0;
    stats->active_contexts = 0;
    
    mutex_unlock(&g_hal_lock);
    
    return 0;
}

int hal_reset(void)
{
    HAL_INFO("Resetting HAL\n");
    
    mutex_lock(&g_hal_lock);
    
    if (!g_hal_initialized) {
        HAL_ERROR("HAL not initialized\n");
        mutex_unlock(&g_hal_lock);
        return -EINVAL;
    }
    
    /* 重置HAL状态 */
    g_hal_state.supported_features = 0xFFFFFFFF;
    
    mutex_unlock(&g_hal_lock);
    
    HAL_INFO("HAL reset successfully\n");
    return 0;
}

/* 模块信息 */
MODULE_AUTHOR("vGPU-Shim-Mdev Development Team");
MODULE_DESCRIPTION("Common HAL Functions for vGPU-Shim-Mdev");
MODULE_LICENSE("GPL v2");
MODULE_VERSION("1.0");