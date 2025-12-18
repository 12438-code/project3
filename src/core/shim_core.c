/**
 * @file shim_core.c
 * @brief vGPU-Shim-Mdev 核心生命周期管理实现
 * 
 * 本文件实现了vGPU-Shim-Mdev项目的核心生命周期管理功能，
 * 包括vGPU设备的创建、初始化、销毁和清理功能。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/atomic.h>
#include <linux/mdev.h>
#include <linux/pci.h>
#include <linux/delay.h>
#include "../../include/shim_core.h"
#include "../../include/hal_interface.h"
#include "../pci/shim_pci.h"
#include "../mmio/shim_mmio.h"

/* 全局变量 */
static struct vgpu_shim_dev *g_shim_dev = NULL;
static DEFINE_MUTEX(g_shim_dev_lock);
static atomic_t g_vgpu_instance_counter = ATOMIC_INIT(0);

/* 内部函数声明 */
static int vgpu_create_hw_resources(struct shim_vgpu_dev *vgpu);
static void vgpu_destroy_hw_resources(struct shim_vgpu_dev *vgpu);
static int vgpu_init_device_state(struct shim_vgpu_dev *vgpu);
static void vgpu_cleanup_device_state(struct shim_vgpu_dev *vgpu);
static void vgpu_update_stats(struct shim_vgpu_dev *vgpu);

/* --- 核心初始化和清理函数 --- */

int vgpu_shim_core_init(void)
{
    int ret = 0;
    
    VGPU_INFO("vgpu_shim_init: initializing vGPU shim core\n");
    
    mutex_lock(&g_shim_dev_lock);
    
    if (g_shim_dev) {
        VGPU_WARN("vgpu_shim_init: already initialized\n");
        mutex_unlock(&g_shim_dev_lock);
        return 0;
    }
    
    /* 分配主设备结构 */
    g_shim_dev = kzalloc(sizeof(*g_shim_dev), GFP_KERNEL);
    if (!g_shim_dev) {
        VGPU_ERROR("vgpu_shim_init: failed to allocate shim device\n");
        ret = -ENOMEM;
        goto out_unlock;
    }
    
    /* 初始化主设备结构 */
    g_shim_dev->max_vgpu_count = 16;  /* 默认最大16个vGPU */
    atomic_set(&g_shim_dev->vgpu_count, 0);
    INIT_LIST_HEAD(&g_shim_dev->vgpu_list);
    mutex_init(&g_shim_dev->vgpu_lock);
    
    /* 初始化HAL层 */
    ret = hal_init(HAL_MODE_MOCK);
    if (ret) {
        VGPU_ERROR("vgpu_shim_init: failed to initialize HAL, ret=%d\n", ret);
        kfree(g_shim_dev);
        g_shim_dev = NULL;
        goto out_unlock;
    }
    
    g_shim_dev->hal_mode = HAL_MODE_MOCK;
    g_shim_dev->hal_state = (struct hal_state *)hal_get_state();
    
    VGPU_INFO("vgpu_shim_init: vGPU shim core initialized successfully\n");
    
out_unlock:
    mutex_unlock(&g_shim_dev_lock);
    return ret;
}

void vgpu_shim_core_exit(void)
{
    VGPU_INFO("vgpu_shim_exit: shutting down vGPU shim core\n");
    
    mutex_lock(&g_shim_dev_lock);
    
    if (!g_shim_dev) {
        mutex_unlock(&g_shim_dev_lock);
        return;
    }
    
    /* 确保所有vGPU设备都已清理 */
    if (atomic_read(&g_shim_dev->vgpu_count) > 0) {
        VGPU_WARN("vgpu_shim_exit: %d vGPU devices still active\n",
                   atomic_read(&g_shim_dev->vgpu_count));
    }
    
    /* 清理HAL层 */
    hal_cleanup();
    
    /* 释放主设备结构 */
    kfree(g_shim_dev);
    g_shim_dev = NULL;
    
    mutex_unlock(&g_shim_dev_lock);
    
    VGPU_INFO("vgpu_shim_exit: vGPU shim core shutdown complete\n");
}

/* --- HAL初始化和清理函数 --- */

int vgpu_shim_init_hal(void)
{
    enum hal_mode mode = HAL_MODE_MOCK;
    int ret;
    
    VGPU_INFO("vgpu_shim_init_hal: Initializing HAL in %s mode\n",
               mode == HAL_MODE_MOCK ? "Mock" : "Real");
    
    /* 初始化HAL层 */
    ret = hal_init(mode);
    if (ret) {
        VGPU_ERROR("vgpu_shim_init_hal: Failed to initialize HAL: %d\n", ret);
        return ret;
    }
    
    /* 打印HAL状态 */
    const struct hal_state *state = hal_get_state();
    if (state) {
        VGPU_INFO("vgpu_shim_init_hal: HAL initialized: version=%s, vendor=%s\n",
                  state->version ? state->version : "unknown",
                  state->vendor_name ? state->vendor_name : "unknown");
    }
    
    return 0;
}

void vgpu_shim_cleanup_hal(void)
{
    VGPU_INFO("vgpu_shim_cleanup_hal: Cleaning up HAL\n");
    
    hal_cleanup();
    
    VGPU_INFO("vgpu_shim_cleanup_hal: HAL cleaned up\n");
}

/* --- 子系统初始化和清理函数 --- */

int vgpu_shim_init_subsystems(void)
{
    VGPU_INFO("vgpu_shim_init_subsystems: Initializing subsystems\n");
    
    /* 这里可以添加其他子系统的初始化 */
    /* 例如：性能监控、调试工具等 */
    
    VGPU_INFO("vgpu_shim_init_subsystems: Subsystems initialized successfully\n");
    return 0;
}

void vgpu_shim_cleanup_subsystems(void)
{
    VGPU_INFO("vgpu_shim_cleanup_subsystems: Cleaning up subsystems\n");
    
    /* 这里可以添加其他子系统的清理 */
    /* 例如：性能监控、调试工具等 */
    
    VGPU_INFO("vgpu_shim_cleanup_subsystems: Subsystems cleaned up\n");
}

/* --- vGPU设备管理函数 --- */

struct shim_vgpu_dev *alloc_vgpu_device(void)
{
    struct shim_vgpu_dev *vgpu;
    
    VGPU_DEBUG("alloc_vgpu_device: allocating new vGPU device\n");
    
    vgpu = kzalloc(sizeof(*vgpu), GFP_KERNEL);
    if (!vgpu) {
        VGPU_ERROR("alloc_vgpu_device: failed to allocate vGPU device\n");
        return NULL;
    }
    
    /* 初始化基本字段 */
    mutex_init(&vgpu->lock);
    atomic_set(&vgpu->ref_count, 1);
    vgpu->state = VGPU_STATE_UNINITIALIZED;
    vgpu->active = false;
    vgpu->instance_id = atomic_inc_return(&g_vgpu_instance_counter);
    
    /* 初始化设备名称 */
    snprintf(vgpu->name, sizeof(vgpu->name), "vgpu%d", vgpu->instance_id);
    
    /* 初始化统计信息 */
    memset(&vgpu->dev_state, 0, sizeof(vgpu->dev_state));
    memset(&vgpu->perf_stats, 0, sizeof(vgpu->perf_stats));
    memset(&vgpu->resource_stats, 0, sizeof(vgpu->resource_stats));
    
    VGPU_INFO("alloc_vgpu_device: allocated vGPU device %s (instance_id=%d)\n",
               vgpu->name, vgpu->instance_id);
    
    return vgpu;
}

void free_vgpu_device(struct shim_vgpu_dev *vgpu)
{
    if (!vgpu) {
        VGPU_ERROR("free_vgpu_device: invalid vGPU device\n");
        return;
    }
    
    VGPU_INFO("free_vgpu_device: freeing vGPU device %s\n", vgpu->name);
    
    /* 确保引用计数为0 */
    if (atomic_read(&vgpu->ref_count) > 0) {
        VGPU_WARN("free_vgpu_device: vGPU %s still has %d references\n",
                   vgpu->name, atomic_read(&vgpu->ref_count));
    }
    
    kfree(vgpu);
}

int init_vgpu_device(struct shim_vgpu_dev *vgpu, struct mdev_device *mdev)
{
    int ret;
    
    if (!vgpu || !mdev) {
        VGPU_ERROR("init_vgpu_device: invalid parameters\n");
        return -EINVAL;
    }
    
    VGPU_INFO("init_vgpu_device: initializing vGPU device %s\n", vgpu->name);
    
    mutex_lock(&vgpu->lock);
    
    if (vgpu->state != VGPU_STATE_UNINITIALIZED) {
        VGPU_ERROR("init_vgpu_device: vGPU %s already initialized\n", vgpu->name);
        ret = -EINVAL;
        goto out_unlock;
    }
    
    /* 设置mdev设备指针 */
    vgpu->mdev = mdev;
    vgpu->dev = mdev_dev(mdev);
    
    /* 初始化设备状态 */
    ret = vgpu_init_device_state(vgpu);
    if (ret) {
        VGPU_ERROR("init_vgpu_device: failed to initialize device state, ret=%d\n", ret);
        goto out_unlock;
    }
    
    /* 初始化PCI配置空间 */
    ret = init_pci_config_space(vgpu);
    if (ret) {
        VGPU_ERROR("init_vgpu_device: failed to initialize PCI config space, ret=%d\n", ret);
        goto out_cleanup_state;
    }
    
    /* 创建硬件资源 */
    ret = vgpu_create_hw_resources(vgpu);
    if (ret) {
        VGPU_ERROR("init_vgpu_device: failed to create hardware resources, ret=%d\n", ret);
        goto out_cleanup_pci;
    }
    
    /* 设置mdev设备驱动数据 */
    dev_set_drvdata(mdev_dev(mdev), vgpu);
    
    /* 更新设备状态为已初始化 */
    vgpu->state = VGPU_STATE_INITIALIZED;
    vgpu->active = true;
    
    /* 添加到全局vGPU列表 */
    mutex_lock(&g_shim_dev_lock);
    if (g_shim_dev) {
        list_add_tail(&vgpu->list, &g_shim_dev->vgpu_list);
        atomic_inc(&g_shim_dev->vgpu_count);
    }
    mutex_unlock(&g_shim_dev_lock);
    
    VGPU_INFO("init_vgpu_device: vGPU device %s initialized successfully\n", vgpu->name);
    
    mutex_unlock(&vgpu->lock);
    return 0;
    
out_cleanup_pci:
    cleanup_pci_config_space(vgpu);
    
out_cleanup_state:
    vgpu_cleanup_device_state(vgpu);
    
out_unlock:
    mutex_unlock(&vgpu->lock);
    return ret;
}

void cleanup_vgpu_device(struct shim_vgpu_dev *vgpu)
{
    if (!vgpu) {
        VGPU_ERROR("cleanup_vgpu_device: invalid vGPU device\n");
        return;
    }
    
    VGPU_INFO("cleanup_vgpu_device: cleaning up vGPU device %s\n", vgpu->name);
    
    mutex_lock(&vgpu->lock);
    
    /* 从全局vGPU列表中移除 */
    mutex_lock(&g_shim_dev_lock);
    if (g_shim_dev && !list_empty(&vgpu->list)) {
        list_del(&vgpu->list);
        atomic_dec(&g_shim_dev->vgpu_count);
    }
    mutex_unlock(&g_shim_dev_lock);
    
    /* 销毁硬件资源 */
    vgpu_destroy_hw_resources(vgpu);
    
    /* 清理PCI配置空间 */
    cleanup_pci_config_space(vgpu);
    
    /* 清理设备状态 */
    vgpu_cleanup_device_state(vgpu);
    
    /* 重置设备状态 */
    vgpu->state = VGPU_STATE_UNINITIALIZED;
    vgpu->active = false;
    
    /* 清除mdev设备驱动数据 */
    if (vgpu->mdev) {
        dev_set_drvdata(mdev_dev(vgpu->mdev), NULL);
        vgpu->mdev = NULL;
    }
    
    vgpu->dev = NULL;
    
    mutex_unlock(&vgpu->lock);
    
    VGPU_INFO("cleanup_vgpu_device: vGPU device %s cleanup complete\n", vgpu->name);
}

/* --- 生命周期管理回调函数 --- */

int shim_create(struct kobject *kobj, struct mdev_device *mdev)
{
    struct shim_vgpu_dev *vgpu;
    int ret;
    
    VGPU_INFO("[CORE] shim_create: creating vGPU device for mdev %s\n",
               dev_name(mdev_dev(mdev)));
    
    /* 分配vGPU设备 */
    vgpu = alloc_vgpu_device();
    if (!vgpu) {
        VGPU_ERROR("[CORE] shim_create: failed to allocate vGPU device\n");
        return -ENOMEM;
    }
    
    /* 初始化vGPU设备 */
    ret = init_vgpu_device(vgpu, mdev);
    if (ret) {
        VGPU_ERROR("[CORE] shim_create: failed to initialize vGPU device, ret=%d\n", ret);
        free_vgpu_device(vgpu);
        return ret;
    }
    
    VGPU_INFO("[CORE] shim_create: vGPU device %s created successfully\n", vgpu->name);
    
    return 0;
}

int shim_remove(struct mdev_device *mdev)
{
    struct shim_vgpu_dev *vgpu;
    
    VGPU_INFO("[CORE] shim_remove: removing vGPU device for mdev %s\n",
               dev_name(mdev_dev(mdev)));
    
    /* 获取vGPU设备指针 */
    vgpu = dev_get_drvdata(mdev_dev(mdev));
    if (!vgpu) {
        VGPU_ERROR("[CORE] shim_remove: no vGPU device associated with mdev\n");
        return -ENODEV;
    }
    
    /* 清理vGPU设备 */
    cleanup_vgpu_device(vgpu);
    
    /* 释放vGPU设备 */
    free_vgpu_device(vgpu);
    
    VGPU_INFO("[CORE] shim_remove: vGPU device removed successfully\n");
    
    return 0;
}

int shim_open(struct mdev_device *mdev)
{
    struct shim_vgpu_dev *vgpu;
    
    VGPU_DEBUG("[CORE] shim_open: opening vGPU device for mdev %s\n",
                dev_name(mdev_dev(mdev)));
    
    vgpu = dev_get_drvdata(mdev_dev(mdev));
    if (!vgpu) {
        VGPU_ERROR("[CORE] shim_open: no vGPU device associated with mdev\n");
        return -ENODEV;
    }
    
    mutex_lock(&vgpu->lock);
    
    if (!vgpu->active) {
        VGPU_ERROR("[CORE] shim_open: vGPU device %s is not active\n", vgpu->name);
        mutex_unlock(&vgpu->lock);
        return -ENODEV;
    }
    
    /* 增加引用计数 */
    atomic_inc(&vgpu->ref_count);
    
    mutex_unlock(&vgpu->lock);
    
    VGPU_DEBUG("[CORE] shim_open: vGPU device %s opened successfully\n", vgpu->name);
    
    return 0;
}

void shim_release(struct mdev_device *mdev)
{
    struct shim_vgpu_dev *vgpu;
    
    VGPU_DEBUG("[CORE] shim_release: releasing vGPU device for mdev %s\n",
                dev_name(mdev_dev(mdev)));
    
    vgpu = dev_get_drvdata(mdev_dev(mdev));
    if (!vgpu) {
        VGPU_ERROR("[CORE] shim_release: no vGPU device associated with mdev\n");
        return;
    }
    
    mutex_lock(&vgpu->lock);
    
    /* 减少引用计数 */
    if (atomic_read(&vgpu->ref_count) > 0) {
        atomic_dec(&vgpu->ref_count);
    } else {
        VGPU_WARN("[CORE] shim_release: vGPU device %s ref_count already 0\n", vgpu->name);
    }
    
    mutex_unlock(&vgpu->lock);
    
    VGPU_DEBUG("[CORE] shim_release: vGPU device %s released successfully\n", vgpu->name);
}

/* --- 设备状态管理函数 --- */

int vgpu_device_start(struct shim_vgpu_dev *vgpu)
{
    int ret = 0;
    
    if (!vgpu) {
        VGPU_ERROR("vgpu_device_start: invalid vGPU device\n");
        return -EINVAL;
    }
    
    VGPU_INFO("vgpu_device_start: starting vGPU device %s\n", vgpu->name);
    
    mutex_lock(&vgpu->lock);
    
    if (vgpu->state == VGPU_STATE_ACTIVE) {
        VGPU_WARN("vgpu_device_start: vGPU %s already active\n", vgpu->name);
        goto out_unlock;
    }
    
    if (vgpu->state != VGPU_STATE_INITIALIZED) {
        VGPU_ERROR("vgpu_device_start: vGPU %s not initialized\n", vgpu->name);
        ret = -EINVAL;
        goto out_unlock;
    }
    
    /* 更新设备状态 */
    vgpu_device_notify_state_change(vgpu, VGPU_STATE_ACTIVE);
    
    VGPU_INFO("vgpu_device_start: vGPU device %s started successfully\n", vgpu->name);
    
out_unlock:
    mutex_unlock(&vgpu->lock);
    return ret;
}

int vgpu_device_stop(struct shim_vgpu_dev *vgpu)
{
    int ret = 0;
    
    if (!vgpu) {
        VGPU_ERROR("vgpu_device_stop: invalid vGPU device\n");
        return -EINVAL;
    }
    
    VGPU_INFO("vgpu_device_stop: stopping vGPU device %s\n", vgpu->name);
    
    mutex_lock(&vgpu->lock);
    
    if (vgpu->state == VGPU_STATE_INITIALIZED) {
        VGPU_WARN("vgpu_device_stop: vGPU %s already stopped\n", vgpu->name);
        goto out_unlock;
    }
    
    if (vgpu->state != VGPU_STATE_ACTIVE) {
        VGPU_ERROR("vgpu_device_stop: vGPU %s not active\n", vgpu->name);
        ret = -EINVAL;
        goto out_unlock;
    }
    
    /* 更新设备状态 */
    vgpu_device_notify_state_change(vgpu, VGPU_STATE_INITIALIZED);
    
    VGPU_INFO("vgpu_device_stop: vGPU device %s stopped successfully\n", vgpu->name);
    
out_unlock:
    mutex_unlock(&vgpu->lock);
    return ret;
}

int vgpu_device_reset(struct shim_vgpu_dev *vgpu)
{
    int ret = 0;
    
    if (!vgpu) {
        VGPU_ERROR("vgpu_device_reset: invalid vGPU device\n");
        return -EINVAL;
    }
    
    VGPU_INFO("vgpu_device_reset: resetting vGPU device %s\n", vgpu->name);
    
    mutex_lock(&vgpu->lock);
    
    /* 保存当前状态 */
    enum vgpu_state old_state = vgpu->state;
    
    /* 停止设备（如果正在运行） */
    if (old_state == VGPU_STATE_ACTIVE) {
        vgpu_device_notify_state_change(vgpu, VGPU_STATE_INITIALIZED);
    }
    
    /* 重置PCI配置空间 */
    ret = reset_pci_config_space(vgpu);
    if (ret) {
        VGPU_ERROR("vgpu_device_reset: failed to reset PCI config space, ret=%d\n", ret);
        goto out_unlock;
    }
    
    /* 重置统计信息 */
    reset_vgpu_stats(vgpu);
    
    /* 恢复之前的状态 */
    if (old_state == VGPU_STATE_ACTIVE) {
        vgpu_device_notify_state_change(vgpu, VGPU_STATE_ACTIVE);
    }
    
    VGPU_INFO("vgpu_device_reset: vGPU device %s reset successfully\n", vgpu->name);
    
out_unlock:
    mutex_unlock(&vgpu->lock);
    return ret;
}

int vgpu_device_get_state(struct shim_vgpu_dev *vgpu, struct vgpu_device_state *state)
{
    if (!vgpu || !state) {
        VGPU_ERROR("vgpu_device_get_state: invalid parameters\n");
        return -EINVAL;
    }
    
    mutex_lock(&vgpu->lock);
    
    state->current_state = vgpu->state;
    state->active_jobs = vgpu->dev_state.active_jobs;
    state->allocated_memory = vgpu->dev_state.allocated_memory;
    state->active_bar_mappings = vgpu->dev_state.active_bar_mappings;
    state->last_activity = vgpu->dev_state.last_activity;
    
    mutex_unlock(&vgpu->lock);
    
    return 0;
}

void vgpu_device_notify_state_change(struct shim_vgpu_dev *vgpu, enum vgpu_state new_state)
{
    if (!vgpu) {
        VGPU_ERROR("vgpu_device_notify_state_change: invalid vGPU device\n");
        return;
    }
    
    enum vgpu_state old_state = vgpu->state;
    
    VGPU_INFO("vgpu_device_notify_state_change: vGPU %s state changed from %d to %d\n",
               vgpu->name, old_state, new_state);
    
    vgpu->state = new_state;
    vgpu->dev_state.last_activity = jiffies;
    
    /* 更新统计信息 */
    vgpu_update_stats(vgpu);
}

/* --- 资源管理函数 --- */

int vgpu_alloc_resources(struct shim_vgpu_dev *vgpu)
{
    int ret;
    
    if (!vgpu) {
        VGPU_ERROR("vgpu_alloc_resources: invalid vGPU device\n");
        return -EINVAL;
    }
    
    VGPU_INFO("vgpu_alloc_resources: allocating resources for vGPU %s\n", vgpu->name);
    
    mutex_lock(&vgpu->lock);
    
    /* 创建硬件资源 */
    ret = vgpu_create_hw_resources(vgpu);
    if (ret) {
        VGPU_ERROR("vgpu_alloc_resources: failed to create hardware resources, ret=%d\n", ret);
        goto out_unlock;
    }
    
    VGPU_INFO("vgpu_alloc_resources: resources allocated for vGPU %s\n", vgpu->name);
    
out_unlock:
    mutex_unlock(&vgpu->lock);
    return ret;
}

void vgpu_free_resources(struct shim_vgpu_dev *vgpu)
{
    if (!vgpu) {
        VGPU_ERROR("vgpu_free_resources: invalid vGPU device\n");
        return;
    }
    
    VGPU_INFO("vgpu_free_resources: freeing resources for vGPU %s\n", vgpu->name);
    
    mutex_lock(&vgpu->lock);
    
    /* 销毁硬件资源 */
    vgpu_destroy_hw_resources(vgpu);
    
    VGPU_INFO("vgpu_free_resources: resources freed for vGPU %s\n", vgpu->name);
    
    mutex_unlock(&vgpu->lock);
}

int vgpu_get_resource_usage(struct shim_vgpu_dev *vgpu, struct vgpu_resource_stats *stats)
{
    if (!vgpu || !stats) {
        VGPU_ERROR("vgpu_get_resource_usage: invalid parameters\n");
        return -EINVAL;
    }
    
    mutex_lock(&vgpu->lock);
    
    stats->memory_usage = vgpu->resource_stats.memory_usage;
    stats->context_count = vgpu->resource_stats.context_count;
    stats->active_mappings = vgpu->resource_stats.active_mappings;
    stats->pending_jobs = vgpu->resource_stats.pending_jobs;
    
    mutex_unlock(&vgpu->lock);
    
    return 0;
}

/* --- 调试和诊断函数 --- */

void dump_vgpu_device(struct shim_vgpu_dev *vgpu)
{
    if (!vgpu) {
        VGPU_ERROR("dump_vgpu_device: invalid vGPU device\n");
        return;
    }
    
    mutex_lock(&vgpu->lock);
    
    VGPU_INFO("dump_vgpu_device: vGPU device %s information:\n", vgpu->name);
    VGPU_INFO("  Instance ID: %d\n", vgpu->instance_id);
    VGPU_INFO("  State: %d\n", vgpu->state);
    VGPU_INFO("  Active: %s\n", vgpu->active ? "Yes" : "No");
    VGPU_INFO("  Ref Count: %d\n", atomic_read(&vgpu->ref_count));
    VGPU_INFO("  HW Context: 0x%p\n", vgpu->hw_ctx);
    VGPU_INFO("  VRAM Object: 0x%p\n", vgpu->vram_obj);
    VGPU_INFO("  VRAM Base HPA: 0x%llx\n", vgpu->vram_base_hpa);
    VGPU_INFO("  MMIO Base: 0x%p\n", vgpu->mmio_base);
    VGPU_INFO("  MMIO Size: 0x%llx\n", vgpu->mmio_size);
    VGPU_INFO("  Active BARs: 0x%x\n", vgpu->active_bars);
    
    /* 转储PCI配置空间 */
    dump_pci_config_space(vgpu);
    
    /* 转储BAR信息 */
    dump_pci_bars(vgpu);
    
    mutex_unlock(&vgpu->lock);
}

void reset_vgpu_stats(struct shim_vgpu_dev *vgpu)
{
    if (!vgpu) {
        VGPU_ERROR("reset_vgpu_stats: invalid vGPU device\n");
        return;
    }
    
    mutex_lock(&vgpu->lock);
    
    /* 重置性能统计 */
    atomic_set(&vgpu->perf_stats.mmio_reads, 0);
    atomic_set(&vgpu->perf_stats.mmio_writes, 0);
    atomic_set(&vgpu->perf_stats.trapped_accesses, 0);
    atomic_set(&vgpu->perf_stats.submitted_jobs, 0);
    atomic_set(&vgpu->perf_stats.completed_jobs, 0);
    vgpu->perf_stats.total_processing_time = 0;
    
    /* 重置设备状态统计 */
    atomic_set(&vgpu->dev_state.active_jobs, 0);
    vgpu->dev_state.allocated_memory = 0;
    vgpu->dev_state.active_bar_mappings = 0;
    vgpu->dev_state.last_activity = jiffies;
    
    /* 重置资源统计 */
    vgpu->resource_stats.memory_usage = 0;
    vgpu->resource_stats.context_count = 0;
    vgpu->resource_stats.active_mappings = 0;
    vgpu->resource_stats.pending_jobs = 0;
    
    mutex_unlock(&vgpu->lock);
    
    VGPU_INFO("reset_vgpu_stats: statistics reset for vGPU %s\n", vgpu->name);
}

int get_vgpu_performance_stats(struct shim_vgpu_dev *vgpu, struct vgpu_performance_stats *stats)
{
    if (!vgpu || !stats) {
        VGPU_ERROR("get_vgpu_performance_stats: invalid parameters\n");
        return -EINVAL;
    }
    
    mutex_lock(&vgpu->lock);
    
    stats->mmio_reads = vgpu->perf_stats.mmio_reads;
    stats->mmio_writes = vgpu->perf_stats.mmio_writes;
    stats->trapped_accesses = vgpu->perf_stats.trapped_accesses;
    stats->submitted_jobs = vgpu->perf_stats.submitted_jobs;
    stats->completed_jobs = vgpu->perf_stats.completed_jobs;
    stats->total_processing_time = vgpu->perf_stats.total_processing_time;
    
    mutex_unlock(&vgpu->lock);
    
    return 0;
}

/* --- 主设备管理函数 --- */

int init_vgpu_shim_dev(struct pci_dev *pdev)
{
    int ret;
    
    VGPU_INFO("init_vgpu_shim_dev: initializing vGPU shim device for PCI device %s\n",
               dev_name(&pdev->dev));
    
    /* 初始化核心模块 */
    ret = vgpu_shim_core_init();
    if (ret) {
        VGPU_ERROR("init_vgpu_shim_dev: failed to initialize vGPU shim core, ret=%d\n", ret);
        return ret;
    }
    
    if (g_shim_dev) {
        g_shim_dev->pdev = pdev;
        g_shim_dev->dev = &pdev->dev;
    }
    
    VGPU_INFO("init_vgpu_shim_dev: vGPU shim device initialized successfully\n");
    
    return 0;
}

void cleanup_vgpu_shim_dev(struct vgpu_shim_dev *shim_dev)
{
    if (!shim_dev) {
        VGPU_ERROR("cleanup_vgpu_shim_dev: invalid shim device\n");
        return;
    }
    
    VGPU_INFO("cleanup_vgpu_shim_dev: cleaning up vGPU shim device\n");
    
    /* 清理核心模块 */
    vgpu_shim_core_exit();
    
    VGPU_INFO("cleanup_vgpu_shim_dev: vGPU shim device cleanup complete\n");
}

struct shim_vgpu_dev *find_vgpu_by_instance(struct vgpu_shim_dev *shim_dev, u32 instance_id)
{
    struct shim_vgpu_dev *vgpu;
    
    if (!shim_dev) {
        VGPU_ERROR("find_vgpu_by_instance: invalid shim device\n");
        return NULL;
    }
    
    mutex_lock(&shim_dev->vgpu_lock);
    
    list_for_each_entry(vgpu, &shim_dev->vgpu_list, list) {
        if (vgpu->instance_id == instance_id) {
            mutex_unlock(&shim_dev->vgpu_lock);
            return vgpu;
        }
    }
    
    mutex_unlock(&shim_dev->vgpu_lock);
    
    return NULL;
}

/* --- 内部辅助函数 --- */

static int vgpu_create_hw_resources(struct shim_vgpu_dev *vgpu)
{
    int ret;
    
    VGPU_DEBUG("vgpu_create_hw_resources: creating hardware resources for vGPU %s\n",
                vgpu->name);
    
    /* 创建硬件上下文 */
    vgpu->hw_ctx = hal_create_context();
    if (!vgpu->hw_ctx) {
        VGPU_ERROR("vgpu_create_hw_resources: failed to create hardware context\n");
        return -ENODEV;
    }
    
    /* 绑定上下文到vGPU */
    ret = hal_bind_context(vgpu->hw_ctx, vgpu);
    if (ret) {
        VGPU_ERROR("vgpu_create_hw_resources: failed to bind context, ret=%d\n", ret);
        hal_destroy_context(vgpu->hw_ctx);
        vgpu->hw_ctx = NULL;
        return ret;
    }
    
    /* 分配显存对象 (256MB) */
    vgpu->vram_obj = hal_alloc_gem(256 * 1024 * 1024);
    if (!vgpu->vram_obj) {
        VGPU_ERROR("vgpu_create_hw_resources: failed to allocate VRAM\n");
        hal_unbind_context(vgpu->hw_ctx);
        hal_destroy_context(vgpu->hw_ctx);
        vgpu->hw_ctx = NULL;
        return -ENOMEM;
    }
    
    /* 获取显存物理地址 */
    vgpu->vram_base_hpa = hal_gem_get_dma_addr(vgpu->vram_obj);
    if (vgpu->vram_base_hpa == 0) {
        VGPU_ERROR("vgpu_create_hw_resources: failed to get VRAM DMA address\n");
        hal_free_gem(vgpu->vram_obj);
        hal_unbind_context(vgpu->hw_ctx);
        hal_destroy_context(vgpu->hw_ctx);
        vgpu->hw_ctx = NULL;
        vgpu->vram_obj = NULL;
        return -ENODEV;
    }
    
    /* 更新资源统计 */
    vgpu->resource_stats.memory_usage = 256 * 1024 * 1024;
    vgpu->resource_stats.context_count = 1;
    
    VGPU_INFO("vgpu_create_hw_resources: hardware resources created for vGPU %s\n",
               vgpu->name);
    VGPU_INFO("  HW Context: 0x%p\n", vgpu->hw_ctx);
    VGPU_INFO("  VRAM Object: 0x%p\n", vgpu->vram_obj);
    VGPU_INFO("  VRAM Base HPA: 0x%llx\n", vgpu->vram_base_hpa);
    
    return 0;
}

static void vgpu_destroy_hw_resources(struct shim_vgpu_dev *vgpu)
{
    VGPU_DEBUG("vgpu_destroy_hw_resources: destroying hardware resources for vGPU %s\n",
                vgpu->name);
    
    /* 释放显存对象 */
    if (vgpu->vram_obj) {
        hal_free_gem(vgpu->vram_obj);
        vgpu->vram_obj = NULL;
        vgpu->vram_base_hpa = 0;
    }
    
    /* 解绑并销毁硬件上下文 */
    if (vgpu->hw_ctx) {
        hal_unbind_context(vgpu->hw_ctx);
        hal_destroy_context(vgpu->hw_ctx);
        vgpu->hw_ctx = NULL;
    }
    
    /* 重置资源统计 */
    vgpu->resource_stats.memory_usage = 0;
    vgpu->resource_stats.context_count = 0;
    
    VGPU_INFO("vgpu_destroy_hw_resources: hardware resources destroyed for vGPU %s\n",
               vgpu->name);
}

static int vgpu_init_device_state(struct shim_vgpu_dev *vgpu)
{
    VGPU_DEBUG("vgpu_init_device_state: initializing device state for vGPU %s\n",
                vgpu->name);
    
    /* 初始化设备状态 */
    vgpu->dev_state.current_state = VGPU_STATE_INITIALIZED;
    atomic_set(&vgpu->dev_state.active_jobs, 0);
    vgpu->dev_state.allocated_memory = 0;
    vgpu->dev_state.active_bar_mappings = 0;
    vgpu->dev_state.last_activity = jiffies;
    
    /* 初始化性能统计 */
    atomic_set(&vgpu->perf_stats.mmio_reads, 0);
    atomic_set(&vgpu->perf_stats.mmio_writes, 0);
    atomic_set(&vgpu->perf_stats.trapped_accesses, 0);
    atomic_set(&vgpu->perf_stats.submitted_jobs, 0);
    atomic_set(&vgpu->perf_stats.completed_jobs, 0);
    vgpu->perf_stats.total_processing_time = 0;
    
    /* 初始化资源统计 */
    vgpu->resource_stats.memory_usage = 0;
    vgpu->resource_stats.context_count = 0;
    vgpu->resource_stats.active_mappings = 0;
    vgpu->resource_stats.pending_jobs = 0;
    
    return 0;
}

static void vgpu_cleanup_device_state(struct shim_vgpu_dev *vgpu)
{
    VGPU_DEBUG("vgpu_cleanup_device_state: cleaning up device state for vGPU %s\n",
                vgpu->name);
    
    /* 重置设备状态 */
    vgpu->dev_state.current_state = VGPU_STATE_UNINITIALIZED;
    atomic_set(&vgpu->dev_state.active_jobs, 0);
    vgpu->dev_state.allocated_memory = 0;
    vgpu->dev_state.active_bar_mappings = 0;
    vgpu->dev_state.last_activity = 0;
    
    /* 重置性能统计 */
    atomic_set(&vgpu->perf_stats.mmio_reads, 0);
    atomic_set(&vgpu->perf_stats.mmio_writes, 0);
    atomic_set(&vgpu->perf_stats.trapped_accesses, 0);
    atomic_set(&vgpu->perf_stats.submitted_jobs, 0);
    atomic_set(&vgpu->perf_stats.completed_jobs, 0);
    vgpu->perf_stats.total_processing_time = 0;
    
    /* 重置资源统计 */
    vgpu->resource_stats.memory_usage = 0;
    vgpu->resource_stats.context_count = 0;
    vgpu->resource_stats.active_mappings = 0;
    vgpu->resource_stats.pending_jobs = 0;
}

static void vgpu_update_stats(struct shim_vgpu_dev *vgpu)
{
    /* 更新最后活动时间 */
    vgpu->dev_state.last_activity = jiffies;
    
    /* 根据状态更新统计信息 */
    switch (vgpu->state) {
    case VGPU_STATE_ACTIVE:
        vgpu->dev_state.active_bar_mappings = vgpu->active_bars;
        break;
    case VGPU_STATE_INITIALIZED:
        vgpu->dev_state.active_bar_mappings = 0;
        break;
    default:
        break;
    }
}

/* --- BAR管理函数 --- */

int init_vgpu_bars(struct shim_vgpu_dev *vgpu)
{
    if (!vgpu) {
        VGPU_ERROR("init_vgpu_bars: invalid vGPU device\n");
        return -EINVAL;
    }
    
    VGPU_DEBUG("init_vgpu_bars: initializing BARs for vGPU %s\n", vgpu->name);
    
    /* 初始化PCI BAR */
    return init_pci_bars(vgpu);
}

void cleanup_vgpu_bars(struct shim_vgpu_dev *vgpu)
{
    if (!vgpu) {
        VGPU_ERROR("cleanup_vgpu_bars: invalid vGPU device\n");
        return;
    }
    
    VGPU_DEBUG("cleanup_vgpu_bars: cleaning up BARs for vGPU %s\n", vgpu->name);
    
    /* 清理PCI BAR */
    /* 这里应该调用PCI模块的清理函数，但目前PCI模块还没有实现 */
}

int map_vgpu_bar(struct shim_vgpu_dev *vgpu, int bar_num)
{
    if (!vgpu || bar_num < 0 || bar_num >= 6) {
        VGPU_ERROR("map_vgpu_bar: invalid parameters\n");
        return -EINVAL;
    }
    
    VGPU_DEBUG("map_vgpu_bar: mapping BAR %d for vGPU %s\n", bar_num, vgpu->name);
    
    /* 映射PCI BAR */
    return map_pci_bar(vgpu, bar_num);
}

void unmap_vgpu_bar(struct shim_vgpu_dev *vgpu, int bar_num)
{
    if (!vgpu || bar_num < 0 || bar_num >= 6) {
        VGPU_ERROR("unmap_vgpu_bar: invalid parameters\n");
        return;
    }
    
    VGPU_DEBUG("unmap_vgpu_bar: unmapping BAR %d for vGPU %s\n", bar_num, vgpu->name);
    
    /* 取消映射PCI BAR */
    unmap_pci_bar(vgpu, bar_num);
}

struct vgpu_bar_info *get_vgpu_bar_info(struct shim_vgpu_dev *vgpu, int bar_num)
{
    if (!vgpu || bar_num < 0 || bar_num >= 6) {
        VGPU_ERROR("get_vgpu_bar_info: invalid parameters\n");
        return NULL;
    }
    
    /* 获取PCI BAR信息 */
    return get_pci_bar_info(vgpu, bar_num);
}

/* 模块信息 */
MODULE_AUTHOR("vGPU-Shim-Mdev Development Team");
MODULE_DESCRIPTION("Core Lifecycle Management for vGPU-Shim-Mdev");
MODULE_LICENSE("GPL v2");
MODULE_VERSION("1.0");