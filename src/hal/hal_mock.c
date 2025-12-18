/**
 * @file hal_mock.c
 * @brief vGPU-Shim-Mdev HAL接口Mock实现
 * 
 * 本文件实现了vGPU-Shim-Mdev项目的硬件抽象层(HAL)接口的Mock版本。
 * Mock实现用于Phase 1开发阶段，使用简单的内存分配和固定值模拟硬件操作。
 * 所有日志都标记为[MOCK]，便于区分真实实现。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/errno.h>
#include <linux/string.h>
#include <linux/printk.h>
#include <linux/mutex.h>
#include <linux/atomic.h>
#include <linux/delay.h>
#include "../../include/hal_interface.h"
#include "../../include/shim_core.h"

/* Mock实现常量定义 */
#define MOCK_CONTEXT_HANDLE     ((hal_ctx_t)0xCAFE)
#define MOCK_GEM_HANDLE_BASE    ((hal_gem_t)0x1000)
#define MOCK_DMA_ADDR_BASE      0x80000000ULL
#define MOCK_MAX_PLANES         4
#define MOCK_MAX_JOBS           64
#define MOCK_MAX_CONTEXTS       32

/* Mock统计信息 */
static struct hal_stats mock_stats = {
    .total_gem_allocations = 0,
    .total_context_creations = 0,
    .total_job_submissions = 0,
    .total_display_operations = 0,
    .allocated_memory_bytes = 0,
    .active_contexts = 0,
};

/* Mock状态信息 */
static struct hal_state mock_state = {
    .current_mode = HAL_MODE_MOCK,
    .version = "1.0-Mock",
    .vendor_name = "Mock-Vendor",
    .supported_features = 0xFFFFFFFF,
};

/* Mock内部数据结构 */
struct mock_gem_object {
    size_t size;
    void *buffer;
    u64 dma_addr;
    u32 handle_id;
    struct list_head list;
};

struct mock_context {
    u32 context_id;
    struct shim_vgpu_dev *bound_vgpu;
    struct list_head gem_list;
    struct list_head list;
};

struct mock_job {
    u64 job_id;
    hal_ctx_t ctx;
    u64 cmd_gpa;
    int status;
    void (*callback)(int status, void *data);
    void *callback_data;
    struct list_head list;
    struct delayed_work work; /* 添加延迟工作结构 */
};

/* Mock全局状态 */
static struct {
    struct mutex lock;
    struct list_head context_list;
    struct list_head job_list;
    atomic_t next_gem_handle;
    atomic_t next_job_id;
    atomic_t next_context_id;
    bool initialized;
} mock_state_data = {
    .lock = __MUTEX_INITIALIZER(mock_state_data.lock),
    .context_list = LIST_HEAD_INIT(mock_state_data.context_list),
    .job_list = LIST_HEAD_INIT(mock_state_data.job_list),
    .next_gem_handle = ATOMIC_INIT(1),
    .next_job_id = ATOMIC_INIT(1),
    .next_context_id = ATOMIC_INIT(1),
    .initialized = false,
};

/* Mock显示平面状态 */
static struct {
    struct hal_plane_info planes[MOCK_MAX_PLANES];
    bool enabled[MOCK_MAX_PLANES];
} mock_display = {0};

/* 辅助函数声明 */
static struct mock_context *find_mock_context(hal_ctx_t ctx);
static struct mock_gem_object *find_mock_gem_object(hal_ctx_t ctx, hal_gem_t gem);
static struct mock_job *find_mock_job(u64 job_id);
static void complete_mock_job(struct mock_job *job, int status);
static void mock_job_work_handler(struct work_struct *work);

/* --- 1. 显存管理 (Resource Slicing) --- */

hal_gem_t hal_alloc_gem(size_t size)
{
    struct mock_gem_object *mock_gem;
    u32 handle_id;
    
    if (!size || size > SZ_1G) {
        pr_err("[MOCK] hal_alloc_gem: invalid size %zu (must be 1-%zu bytes)\n",
               size, (size_t)SZ_1G);
        return NULL;
    }
    
    /* 检查全局内存使用量 */
    mutex_lock(&mock_state_data.lock);
    if (mock_stats.allocated_memory_bytes + size > SZ_2G) {
        mutex_unlock(&mock_state_data.lock);
        pr_err("[MOCK] hal_alloc_gem: would exceed global memory limit (current: %zu, requested: %zu, limit: %zu)\n",
               (size_t)mock_stats.allocated_memory_bytes, size, (size_t)SZ_2G);
        return NULL;
    }
    mutex_unlock(&mock_state_data.lock);
    
    mock_gem = kzalloc(sizeof(*mock_gem), GFP_KERNEL);
    if (!mock_gem) {
        pr_err("[MOCK] hal_alloc_gem: allocation failed\n");
        return NULL;
    }
    
    /* 使用vzalloc替代kzalloc，更好地处理大内存分配 */
    mock_gem->buffer = vzalloc(size);
    if (!mock_gem->buffer) {
        pr_err("[MOCK] hal_alloc_gem: buffer allocation failed for %zu bytes\n", size);
        kfree(mock_gem);
        return NULL;
    }
    
    handle_id = atomic_inc_return(&mock_state_data.next_gem_handle);
    mock_gem->size = size;
    mock_gem->dma_addr = MOCK_DMA_ADDR_BASE + (handle_id * PAGE_SIZE);
    mock_gem->handle_id = handle_id;
    INIT_LIST_HEAD(&mock_gem->list);
    
    mutex_lock(&mock_state_data.lock);
    mock_stats.total_gem_allocations++;
    mock_stats.allocated_memory_bytes += size;
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_alloc_gem: allocated %zu bytes, handle=0x%x, dma_addr=0x%llx\n",
            size, handle_id, mock_gem->dma_addr);
    
    return (hal_gem_t)mock_gem;
}

u64 hal_gem_get_dma_addr(hal_gem_t gem)
{
    struct mock_gem_object *mock_gem = (struct mock_gem_object *)gem;
    
    if (!mock_gem) {
        pr_err("[MOCK] hal_gem_get_dma_addr: invalid gem handle\n");
        return 0;
    }
    
    pr_debug("[MOCK] hal_gem_get_dma_addr: gem=0x%p, dma_addr=0x%llx\n",
             gem, mock_gem->dma_addr);
    
    return mock_gem->dma_addr;
}

void hal_free_gem(hal_gem_t gem)
{
    struct mock_gem_object *mock_gem = (struct mock_gem_object *)gem;
    
    if (!mock_gem) {
        pr_err("[MOCK] hal_free_gem: invalid gem handle\n");
        return;
    }
    
    mutex_lock(&mock_state_data.lock);
    
    /* 从所有上下文的GEM列表中移除 */
    struct mock_context *ctx;
    list_for_each_entry(ctx, &mock_state_data.context_list, list) {
        struct mock_gem_object *gem_entry, *tmp;
        list_for_each_entry_safe(gem_entry, tmp, &ctx->gem_list, list) {
            if (gem_entry == mock_gem) {
                list_del(&gem_entry->list);
                break;
            }
        }
    }
    
    mock_stats.allocated_memory_bytes -= mock_gem->size;
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_free_gem: freed %zu bytes, handle=0x%x\n",
            mock_gem->size, mock_gem->handle_id);
    
    vfree(mock_gem->buffer);
    kfree(mock_gem);
}

int hal_map_vram_to_guest(hal_gem_t gem, u64 gpa, size_t size)
{
    struct mock_gem_object *mock_gem = (struct mock_gem_object *)gem;
    
    if (!mock_gem || !gpa || !size) {
        pr_err("[MOCK] hal_map_vram_to_guest: invalid parameters\n");
        return -EINVAL;
    }
    
    if (size > mock_gem->size) {
        pr_err("[MOCK] hal_map_vram_to_guest: size %zu exceeds gem size %zu\n",
               size, mock_gem->size);
        return -EINVAL;
    }
    
    pr_info("[MOCK] hal_map_vram_to_guest: gem=0x%p, gpa=0x%llx, size=%zu\n",
            gem, gpa, size);
    
    /* Mock实现中，我们只是记录映射关系，不进行实际映射 */
    return 0;
}

void hal_unmap_vram_from_guest(hal_gem_t gem, u64 gpa)
{
    struct mock_gem_object *mock_gem = (struct mock_gem_object *)gem;
    
    if (!mock_gem) {
        pr_err("[MOCK] hal_unmap_vram_from_guest: invalid gem handle\n");
        return;
    }
    
    pr_info("[MOCK] hal_unmap_vram_from_guest: gem=0x%p, gpa=0x%llx\n", gem, gpa);
    
    /* Mock实现中，我们只是记录取消映射关系 */
}

/* --- 2. 上下文管理 (Compute Isolation) --- */

hal_ctx_t hal_create_context(void)
{
    struct mock_context *mock_ctx;
    u32 context_id;
    
    /* 检查是否超过最大上下文数 */
    mutex_lock(&mock_state_data.lock);
    if (mock_stats.active_contexts >= MOCK_MAX_CONTEXTS) {
        mutex_unlock(&mock_state_data.lock);
        pr_err("[MOCK] hal_create_context: maximum contexts reached (%u)\n",
               MOCK_MAX_CONTEXTS);
        return NULL;
    }
    mutex_unlock(&mock_state_data.lock);
    
    mock_ctx = kzalloc(sizeof(*mock_ctx), GFP_KERNEL);
    if (!mock_ctx) {
        pr_err("[MOCK] hal_create_context: context allocation failed\n");
        return NULL;
    }
    
    context_id = atomic_inc_return(&mock_state_data.next_context_id);
    mock_ctx->context_id = context_id;
    mock_ctx->bound_vgpu = NULL;
    INIT_LIST_HEAD(&mock_ctx->gem_list);
    INIT_LIST_HEAD(&mock_ctx->list);
    
    mutex_lock(&mock_state_data.lock);
    list_add_tail(&mock_ctx->list, &mock_state_data.context_list);
    mock_stats.total_context_creations++;
    mock_stats.active_contexts++;
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_create_context: created context %d\n", context_id);
    
    return (hal_ctx_t)mock_ctx;
}

void hal_destroy_context(hal_ctx_t ctx)
{
    struct mock_context *mock_ctx = find_mock_context(ctx);
    struct mock_gem_object *gem, *tmp;
    
    if (!mock_ctx) {
        pr_err("[MOCK] hal_destroy_context: invalid context handle\n");
        return;
    }
    
    mutex_lock(&mock_state_data.lock);
    
    /* 释放上下文关联的所有GEM对象 */
    list_for_each_entry_safe(gem, tmp, &mock_ctx->gem_list, list) {
        list_del(&gem->list);
        mock_stats.allocated_memory_bytes -= gem->size;
        kfree(gem->buffer);
        kfree(gem);
    }
    
    list_del(&mock_ctx->list);
    mock_stats.active_contexts--;
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_destroy_context: destroyed context %d\n", mock_ctx->context_id);
    
    kfree(mock_ctx);
}

int hal_bind_context(hal_ctx_t ctx, struct shim_vgpu_dev *vgpu)
{
    struct mock_context *mock_ctx = find_mock_context(ctx);
    
    if (!mock_ctx) {
        pr_err("[MOCK] hal_bind_context: invalid context handle\n");
        return -EINVAL;
    }
    
    if (!vgpu) {
        pr_err("[MOCK] hal_bind_context: invalid vgpu device\n");
        return -EINVAL;
    }
    
    mock_ctx->bound_vgpu = vgpu;
    
    pr_info("[MOCK] hal_bind_context: bound context %d to vGPU %s\n",
            mock_ctx->context_id, vgpu->name);
    
    return 0;
}

void hal_unbind_context(hal_ctx_t ctx)
{
    struct mock_context *mock_ctx = find_mock_context(ctx);
    
    if (!mock_ctx) {
        pr_err("[MOCK] hal_unbind_context: invalid context handle\n");
        return;
    }
    
    pr_info("[MOCK] hal_unbind_context: unbound context %d from vGPU %s\n",
            mock_ctx->context_id, 
            mock_ctx->bound_vgpu ? mock_ctx->bound_vgpu->name : "none");
    
    mock_ctx->bound_vgpu = NULL;
}

int hal_switch_context(hal_ctx_t old_ctx, hal_ctx_t new_ctx)
{
    struct mock_context *mock_old_ctx = find_mock_context(old_ctx);
    struct mock_context *mock_new_ctx = find_mock_context(new_ctx);
    
    if (!mock_old_ctx || !mock_new_ctx) {
        pr_err("[MOCK] hal_switch_context: invalid context handles\n");
        return -EINVAL;
    }
    
    pr_info("[MOCK] hal_switch_context: switching from context %d to %d\n",
            mock_old_ctx->context_id, mock_new_ctx->context_id);
    
    /* Mock实现中，我们只是记录切换操作 */
    msleep(1); /* 模拟切换延迟 */
    
    return 0;
}

/* --- 3. 指令流提交 (Command Submission) --- */

int hal_submit_job(hal_ctx_t ctx, u64 cmd_gpa)
{
    struct mock_context *mock_ctx = find_mock_context(ctx);
    
    if (!mock_ctx) {
        pr_err("[MOCK] hal_submit_job: invalid context handle\n");
        return -EINVAL;
    }
    
    if (!cmd_gpa) {
        pr_err("[MOCK] hal_submit_job: invalid cmd_gpa\n");
        return -EINVAL;
    }
    
    mutex_lock(&mock_state_data.lock);
    mock_stats.total_job_submissions++;
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_submit_job: context %d submitted job at GPA 0x%llx\n",
            mock_ctx->context_id, cmd_gpa);
    
    /* Mock实现中，我们只是模拟作业执行 */
    msleep(10); /* 模拟作业执行时间 */
    
    return 0;
}

int hal_submit_job_async(hal_ctx_t ctx, u64 cmd_gpa, 
                        void (*callback)(int status, void *data), void *data)
{
    struct mock_context *mock_ctx = find_mock_context(ctx);
    struct mock_job *mock_job;
    u64 job_id;
    
    if (!mock_ctx) {
        pr_err("[MOCK] hal_submit_job_async: invalid context handle\n");
        return -EINVAL;
    }
    
    if (!cmd_gpa) {
        pr_err("[MOCK] hal_submit_job_async: invalid cmd_gpa\n");
        return -EINVAL;
    }
    
    mock_job = kzalloc(sizeof(*mock_job), GFP_KERNEL);
    if (!mock_job) {
        pr_err("[MOCK] hal_submit_job_async: job allocation failed\n");
        return -ENOMEM;
    }
    
    job_id = atomic_inc_return(&mock_state_data.next_job_id);
    mock_job->job_id = job_id;
    mock_job->ctx = ctx;
    mock_job->cmd_gpa = cmd_gpa;
    mock_job->status = 0; /* 初始状态为成功 */
    mock_job->callback = callback;
    mock_job->callback_data = data;
    INIT_LIST_HEAD(&mock_job->list);
    INIT_DELAYED_WORK(&mock_job->work, mock_job_work_handler); /* 初始化延迟工作 */
    
    mutex_lock(&mock_state_data.lock);
    list_add_tail(&mock_job->list, &mock_state_data.job_list);
    mock_stats.total_job_submissions++;
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_submit_job_async: context %d submitted async job %llu at GPA 0x%llx\n",
            mock_ctx->context_id, job_id, cmd_gpa);
    
    /* 模拟异步作业执行 */
    schedule_delayed_work(&mock_job->work, msecs_to_jiffies(50));
    
    return job_id;
}

int hal_cancel_job(hal_ctx_t ctx, u64 job_id)
{
    struct mock_job *mock_job = find_mock_job(job_id);
    
    if (!mock_job) {
        pr_err("[MOCK] hal_cancel_job: job %llu not found\n", job_id);
        return -EINVAL;
    }
    
    if (mock_job->ctx != ctx) {
        pr_err("[MOCK] hal_cancel_job: job %llu does not belong to context %p\n",
               job_id, ctx);
        return -EINVAL;
    }
    
    mutex_lock(&mock_state_data.lock);
    list_del(&mock_job->list);
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_cancel_job: cancelled job %llu\n", job_id);
    
    if (mock_job->callback) {
        mock_job->callback(-ECANCELED, mock_job->callback_data);
    }
    
    kfree(mock_job);
    return 0;
}

int hal_query_job_status(hal_ctx_t ctx, u64 job_id, struct hal_job_status *status)
{
    struct mock_job *mock_job = find_mock_job(job_id);
    
    if (!mock_job) {
        pr_err("[MOCK] hal_query_job_status: job %llu not found\n", job_id);
        return -EINVAL;
    }
    
    if (!status) {
        pr_err("[MOCK] hal_query_job_status: invalid status pointer\n");
        return -EINVAL;
    }
    
    status->job_id = job_id;
    status->status = mock_job->status;
    status->completion_percentage = 100; /* Mock中总是100% */
    status->elapsed_time_ms = 50; /* Mock中固定50ms */
    
    pr_debug("[MOCK] hal_query_job_status: job %llu status %d\n",
             job_id, mock_job->status);
    
    return 0;
}

int hal_wait_job_completion(hal_ctx_t ctx, u64 job_id, u32 timeout_ms)
{
    struct mock_job *mock_job = find_mock_job(job_id);
    unsigned long timeout_jiffies;
    
    if (!mock_job) {
        pr_err("[MOCK] hal_wait_job_completion: job %llu not found\n", job_id);
        return -EINVAL;
    }
    
    if (mock_job->ctx != ctx) {
        pr_err("[MOCK] hal_wait_job_completion: job %llu does not belong to context %p\n",
               job_id, ctx);
        return -EINVAL;
    }
    
    timeout_jiffies = timeout_ms ? msecs_to_jiffies(timeout_ms) : MAX_SCHEDULE_TIMEOUT;
    
    pr_info("[MOCK] hal_wait_job_completion: waiting for job %llu completion, timeout=%ums\n",
            job_id, timeout_ms);
    
    /* Mock实现中，我们只是等待固定时间 */
    msleep(min(timeout_ms ?: 50, 50));
    
    return mock_job->status;
}

/* --- 4. 显示控制 (Display/KMS) --- */

int hal_set_display_plane(int plane_id, hal_gem_t gem)
{
    struct mock_gem_object *mock_gem = (struct mock_gem_object *)gem;
    
    if (plane_id < 0 || plane_id >= MOCK_MAX_PLANES) {
        pr_err("[MOCK] hal_set_display_plane: invalid plane_id %d\n", plane_id);
        return -EINVAL;
    }
    
    if (gem && !mock_gem) {
        pr_err("[MOCK] hal_set_display_plane: invalid gem handle\n");
        return -EINVAL;
    }
    
    mutex_lock(&mock_state_data.lock);
    mock_display.planes[plane_id].plane_id = plane_id;
    mock_display.planes[plane_id].bound_gem = gem;
    mock_display.planes[plane_id].enabled = gem ? true : false;
    if (mock_gem) {
        mock_display.planes[plane_id].width = 1920; /* Mock固定分辨率 */
        mock_display.planes[plane_id].height = 1080;
        mock_display.planes[plane_id].format = 0x34325258; /* XR24格式 */
    }
    mock_display.enabled[plane_id] = gem ? true : false;
    mock_stats.total_display_operations++;
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_set_display_plane: plane %d set to gem 0x%p\n",
            plane_id, gem);
    
    return 0;
}

int hal_get_display_plane_info(int plane_id, struct hal_plane_info *info)
{
    if (plane_id < 0 || plane_id >= MOCK_MAX_PLANES) {
        pr_err("[MOCK] hal_get_display_plane_info: invalid plane_id %d\n", plane_id);
        return -EINVAL;
    }
    
    if (!info) {
        pr_err("[MOCK] hal_get_display_plane_info: invalid info pointer\n");
        return -EINVAL;
    }
    
    mutex_lock(&mock_state_data.lock);
    *info = mock_display.planes[plane_id];
    mutex_unlock(&mock_state_data.lock);
    
    pr_debug("[MOCK] hal_get_display_plane_info: plane %d info retrieved\n", plane_id);
    
    return 0;
}

int hal_update_display_mode(struct hal_display_mode *mode)
{
    if (!mode) {
        pr_err("[MOCK] hal_update_display_mode: invalid mode pointer\n");
        return -EINVAL;
    }
    
    pr_info("[MOCK] hal_update_display_mode: %dx%d@%dHz, format=0x%x\n",
            mode->width, mode->height, mode->refresh_rate, mode->pixel_format);
    
    /* Mock实现中，我们只是记录显示模式更新 */
    return 0;
}

int hal_enable_display_output(int output_id, bool enable)
{
    pr_info("[MOCK] hal_enable_display_output: output %d %s\n",
            output_id, enable ? "enabled" : "disabled");
    
    /* Mock实现中，我们只是记录输出状态变化 */
    return 0;
}

/* --- 5. HAL管理接口 --- */

int hal_init(enum hal_mode mode)
{
    if (mode != HAL_MODE_MOCK) {
        pr_err("[MOCK] hal_init: only HAL_MODE_MOCK supported in mock implementation\n");
        return -EINVAL;
    }
    
    mutex_lock(&mock_state_data.lock);
    
    if (mock_state_data.initialized) {
        pr_warn("[MOCK] hal_init: already initialized\n");
        mutex_unlock(&mock_state_data.lock);
        return 0;
    }
    
    /* 初始化Mock显示平面 */
    for (int i = 0; i < MOCK_MAX_PLANES; i++) {
        mock_display.planes[i].plane_id = i;
        mock_display.planes[i].width = 1920;
        mock_display.planes[i].height = 1080;
        mock_display.planes[i].format = 0x34325258; /* XR24格式 */
        mock_display.planes[i].bound_gem = NULL;
        mock_display.planes[i].enabled = false;
        mock_display.enabled[i] = false;
    }
    
    mock_state.current_mode = mode;
    mock_state_data.initialized = true;
    
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_init: initialized in mock mode\n");
    
    return 0;
}

void hal_cleanup(void)
{
    struct mock_context *ctx, *tmp_ctx;
    struct mock_job *job, *tmp_job;
    
    mutex_lock(&mock_state_data.lock);
    
    if (!mock_state_data.initialized) {
        mutex_unlock(&mock_state_data.lock);
        return;
    }
    
    /* 清理所有上下文 */
    list_for_each_entry_safe(ctx, tmp_ctx, &mock_state_data.context_list, list) {
        struct mock_gem_object *gem, *tmp_gem;
        
        /* 释放上下文关联的所有GEM对象 */
        list_for_each_entry_safe(gem, tmp_gem, &ctx->gem_list, list) {
            list_del(&gem->list);
            vfree(gem->buffer);
            kfree(gem);
        }
        
        list_del(&ctx->list);
        kfree(ctx);
    }
    
    /* 清理所有作业 */
    list_for_each_entry_safe(job, tmp_job, &mock_state_data.job_list, list) {
        list_del(&job->list);
        kfree(job);
    }
    
    /* 重置统计信息 */
    memset(&mock_stats, 0, sizeof(mock_stats));
    
    mock_state_data.initialized = false;
    
    mutex_unlock(&mock_state_data.lock);
    
    pr_info("[MOCK] hal_cleanup: cleanup completed\n");
}

const struct hal_state *hal_get_state(void)
{
    return &mock_state;
}

int hal_switch_mode(enum hal_mode mode)
{
    if (mode != HAL_MODE_MOCK) {
        pr_err("[MOCK] hal_switch_mode: only HAL_MODE_MOCK supported\n");
        return -EINVAL;
    }
    
    pr_info("[MOCK] hal_switch_mode: switching to mock mode\n");
    
    mutex_lock(&mock_state_data.lock);
    mock_state.current_mode = mode;
    mutex_unlock(&mock_state_data.lock);
    
    return 0;
}

/* --- 6. 调试和诊断接口 --- */

int hal_get_stats(struct hal_stats *stats)
{
    if (!stats) {
        pr_err("[MOCK] hal_get_stats: invalid stats pointer\n");
        return -EINVAL;
    }
    
    mutex_lock(&mock_state_data.lock);
    *stats = mock_stats;
    mutex_unlock(&mock_state_data.lock);
    
    pr_debug("[MOCK] hal_get_stats: stats retrieved\n");
    
    return 0;
}

int hal_reset(void)
{
    pr_info("[MOCK] hal_reset: resetting HAL state\n");
    
    hal_cleanup();
    return hal_init(HAL_MODE_MOCK);
}

/* --- 辅助函数实现 --- */

static struct mock_context *find_mock_context(hal_ctx_t ctx)
{
    struct mock_context *mock_ctx;
    
    if (!ctx) {
        return NULL;
    }
    
    mutex_lock(&mock_state_data.lock);
    list_for_each_entry(mock_ctx, &mock_state_data.context_list, list) {
        if (mock_ctx == (struct mock_context *)ctx) {
            mutex_unlock(&mock_state_data.lock);
            return mock_ctx;
        }
    }
    mutex_unlock(&mock_state_data.lock);
    
    return NULL;
}

static struct mock_gem_object *find_mock_gem_object(hal_ctx_t ctx, hal_gem_t gem)
{
    struct mock_context *mock_ctx = find_mock_context(ctx);
    struct mock_gem_object *mock_gem;
    
    if (!mock_ctx) {
        return NULL;
    }
    
    mutex_lock(&mock_state_data.lock);
    list_for_each_entry(mock_gem, &mock_ctx->gem_list, list) {
        if (mock_gem == (struct mock_gem_object *)gem) {
            mutex_unlock(&mock_state_data.lock);
            return mock_gem;
        }
    }
    mutex_unlock(&mock_state_data.lock);
    
    return NULL;
}

static struct mock_job *find_mock_job(u64 job_id)
{
    struct mock_job *mock_job;
    
    mutex_lock(&mock_state_data.lock);
    list_for_each_entry(mock_job, &mock_state_data.job_list, list) {
        if (mock_job->job_id == job_id) {
            mutex_unlock(&mock_state_data.lock);
            return mock_job;
        }
    }
    mutex_unlock(&mock_state_data.lock);
    
    return NULL;
}

static void complete_mock_job(struct mock_job *job, int status)
{
    if (!job) {
        return;
    }
    
    mutex_lock(&mock_state_data.lock);
    
    if (job->callback) {
        job->callback(status, job->callback_data);
    }
    
    list_del(&job->list);
    mutex_unlock(&mock_state_data.lock);
    
    kfree(job);
}

/* 延迟工作处理函数 */
static void mock_job_work_handler(struct work_struct *work)
{
    struct mock_job *job = container_of(work, struct mock_job, work.work);
    
    if (job) {
        complete_mock_job(job, 0); /* 完成状态为0表示成功 */
    }
}

/* 模块信息 */
MODULE_AUTHOR("vGPU-Shim-Mdev Development Team");
MODULE_DESCRIPTION("Mock HAL Implementation for vGPU-Shim-Mdev");
MODULE_LICENSE("GPL v2");
MODULE_VERSION("1.0");