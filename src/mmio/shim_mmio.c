/**
 * @file shim_mmio.c
 * @brief vGPU-Shim-Mdev MMIO拦截机制实现
 * 
 * 本文件实现了vGPU-Shim-Mdev项目的MMIO拦截机制，
 * 包括MMIO读写拦截、寄存器访问模式识别、Doorbell寄存器检测等。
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
#include <linux/list.h>
#include <linux/hashtable.h>
#include <linux/jiffies.h>
#include <linux/delay.h>
#include "../../include/shim_core.h"
#include "../../include/hal_interface.h"
#include "shim_mmio.h"

/* 日志宏定义 */
#define MMIO_DEBUG(fmt, ...)   pr_debug("[MMIO] " fmt, ##__VA_ARGS__)
#define MMIO_INFO(fmt, ...)    pr_info("[MMIO] " fmt, ##__VA_ARGS__)
#define MMIO_WARN(fmt, ...)    pr_warn("[MMIO] " fmt, ##__VA_ARGS__)
#define MMIO_ERROR(fmt, ...)   pr_err("[MMIO] " fmt, ##__VA_ARGS__)

/* 内部辅助函数声明 */
static struct shim_mmio_access_record *find_access_record(
    struct shim_mmio_context *ctx, u64 offset);
static struct shim_mmio_access_pattern *find_access_pattern(
    struct shim_mmio_context *ctx, u64 offset);
static void update_access_stats(struct shim_mmio_context *ctx, u64 offset, 
                               u32 size, enum shim_mmio_access_type type);
static int analyze_doorbell_pattern(struct shim_mmio_context *ctx, u64 offset);
static void update_pattern_confidence(struct shim_mmio_access_pattern *pattern);

/* --- MMIO上下文管理函数 --- */

struct shim_mmio_context *shim_mmio_init_context(struct shim_vgpu_dev *vgpu)
{
    struct shim_mmio_context *ctx;
    
    if (!vgpu) {
        MMIO_ERROR("shim_mmio_init_context: invalid vgpu device\n");
        return NULL;
    }
    
    MMIO_INFO("shim_mmio_init_context: initializing MMIO context for vGPU %s\n", vgpu->name);
    
    ctx = kzalloc(sizeof(*ctx), GFP_KERNEL);
    if (!ctx) {
        MMIO_ERROR("shim_mmio_init_context: failed to allocate context\n");
        return NULL;
    }
    
    /* 初始化基本字段 */
    ctx->vgpu = vgpu;
    mutex_init(&ctx->lock);
    INIT_LIST_HEAD(&ctx->region_list);
    ctx->active_regions = 0;
    
    /* 初始化哈希表 */
    hash_init(ctx->access_hash);
    hash_init(ctx->pattern_hash);
    
    /* 初始化学习配置 - 确保学习模式已启用 */
    ctx->learning_enabled = 1;
    MMIO_INFO("shim_mmio_init_context: learning mode enabled for vGPU %s\n", vgpu->name);
    
    /* 初始化Doorbell配置 */
    ctx->doorbell_offset = SHIM_MMIO_DOORBELL_OFFSET;
    ctx->doorbell_bar = 0;
    ctx->doorbell_detected = false;
    
    /* 初始化统计信息 */
    atomic_set(&ctx->stats.total_reads, 0);
    atomic_set(&ctx->stats.total_writes, 0);
    atomic_set(&ctx->stats.trapped_reads, 0);
    atomic_set(&ctx->stats.trapped_writes, 0);
    atomic_set(&ctx->stats.doorbell_hits, 0);
    atomic_set(&ctx->stats.submitted_jobs, 0);
    ctx->stats.total_read_bytes = 0;
    ctx->stats.total_write_bytes = 0;
    ctx->stats.first_access_time = jiffies;
    ctx->stats.last_access_time = jiffies;
    
    /* 初始化调试配置 */
    ctx->debug_enabled = false;
    ctx->debug_level = 0;
    
    /* 初始化自适应配置 - 启用自适应学习 */
    ctx->adaptive_enabled = true;
    ctx->adaptation_threshold = 10;
    ctx->pattern_confidence = 80;
    MMIO_INFO("shim_mmio_init_context: adaptive learning enabled for vGPU %s\n", vgpu->name);
    
    MMIO_INFO("shim_mmio_init_context: MMIO context initialized for vGPU %s\n", vgpu->name);
    
    return ctx;
}

void shim_mmio_cleanup_context(struct shim_mmio_context *ctx)
{
    struct shim_mmio_region *region, *tmp_region;
    struct shim_mmio_access_record *record;
    struct shim_mmio_access_pattern *pattern;
    int bkt;
    
    if (!ctx) {
        MMIO_ERROR("shim_mmio_cleanup_context: invalid context\n");
        return;
    }
    
    MMIO_INFO("shim_mmio_cleanup_context: cleaning up MMIO context for vGPU %s\n", 
              ctx->vgpu ? ctx->vgpu->name : "unknown");
    
    mutex_lock(&ctx->lock);
    
    /* 清理MMIO区域列表 */
    list_for_each_entry_safe(region, tmp_region, &ctx->region_list, list) {
        list_del(&region->list);
        kfree(region);
    }
    
    /* 清理访问记录哈希表 */
    hash_for_each(ctx->access_hash, bkt, record, hash) {
        hash_del(&record->hash);
        kfree(record);
    }
    
    /* 清理访问模式哈希表 */
    hash_for_each(ctx->pattern_hash, bkt, pattern, hash) {
        hash_del(&pattern->hash);
        kfree(pattern);
    }
    
    mutex_unlock(&ctx->lock);
    
    kfree(ctx);
    
    MMIO_INFO("shim_mmio_cleanup_context: MMIO context cleanup complete\n");
}

struct shim_mmio_context *shim_mmio_get_context(struct shim_vgpu_dev *vgpu)
{
    /* 在实际实现中，MMIO上下文可能存储在vGPU设备结构中 */
    /* 这里简化实现，返回一个静态上下文 */
    static struct shim_mmio_context *static_ctx = NULL;
    
    if (!vgpu) {
        MMIO_ERROR("shim_mmio_get_context: invalid vgpu device\n");
        return NULL;
    }
    
    if (!static_ctx) {
        static_ctx = shim_mmio_init_context(vgpu);
    }
    
    return static_ctx;
}

/* --- MMIO区域管理函数 --- */

int shim_mmio_add_region(struct shim_mmio_context *ctx, u64 start, u64 size, 
                        u32 bar_index, enum shim_mmio_reg_type type, const char *name)
{
    struct shim_mmio_region *region;
    
    if (!ctx || !name) {
        MMIO_ERROR("shim_mmio_add_region: invalid parameters\n");
        return -EINVAL;
    }
    
    if (size == 0) {
        MMIO_ERROR("shim_mmio_add_region: invalid size\n");
        return -EINVAL;
    }
    
    if (bar_index >= SHIM_MMIO_MAX_BARS) {
        MMIO_ERROR("shim_mmio_add_region: invalid bar index %u\n", bar_index);
        return -EINVAL;
    }
    
    /* 检查是否与现有区域重叠 */
    region = shim_mmio_find_region(ctx, start);
    if (region) {
        MMIO_WARN("shim_mmio_add_region: region at 0x%llx already exists\n", start);
        return -EEXIST;
    }
    
    region = kzalloc(sizeof(*region), GFP_KERNEL);
    if (!region) {
        MMIO_ERROR("shim_mmio_add_region: failed to allocate region\n");
        return -ENOMEM;
    }
    
    region->start = start;
    region->end = start + size - 1;
    region->size = size;
    region->bar_index = bar_index;
    region->type = type;
    region->active = true;
    region->trapped = (type != SHIM_MMIO_REG_UNKNOWN);
    strncpy(region->name, name, sizeof(region->name) - 1);
    region->name[sizeof(region->name) - 1] = '\0';
    INIT_LIST_HEAD(&region->list);
    
    mutex_lock(&ctx->lock);
    list_add_tail(&region->list, &ctx->region_list);
    ctx->active_regions++;
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("shim_mmio_add_region: added region '%s' at 0x%llx-0x%llx (size=0x%llx, bar=%u, type=%d)\n",
              name, start, region->end, size, bar_index, type);
    
    return 0;
}

int shim_mmio_remove_region(struct shim_mmio_context *ctx, u64 start)
{
    struct shim_mmio_region *region;
    
    if (!ctx) {
        MMIO_ERROR("shim_mmio_remove_region: invalid context\n");
        return -EINVAL;
    }
    
    mutex_lock(&ctx->lock);
    
    region = shim_mmio_find_region(ctx, start);
    if (!region) {
        mutex_unlock(&ctx->lock);
        MMIO_ERROR("shim_mmio_remove_region: region at 0x%llx not found\n", start);
        return -ENOENT;
    }
    
    list_del(&region->list);
    ctx->active_regions--;
    
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("shim_mmio_remove_region: removed region '%s' at 0x%llx\n", 
              region->name, start);
    
    kfree(region);
    return 0;
}

struct shim_mmio_region *shim_mmio_find_region(struct shim_mmio_context *ctx, u64 offset)
{
    struct shim_mmio_region *region;
    
    if (!ctx) {
        return NULL;
    }
    
    list_for_each_entry(region, &ctx->region_list, list) {
        if (region->active && offset >= region->start && offset <= region->end) {
            return region;
        }
    }
    
    return NULL;
}

/* --- MMIO读写拦截函数 --- */

enum shim_mmio_result shim_read(struct shim_mmio_context *ctx, 
                               u64 offset, u32 size, void *data)
{
    struct shim_mmio_region *region;
    enum shim_mmio_result result = SHIM_MMIO_SUCCESS;
    u64 bar_offset;
    u32 read_data = 0;
    
    if (!ctx || !data) {
        MMIO_ERROR("shim_read: invalid parameters\n");
        return SHIM_MMIO_ERROR;
    }
    
    if (size != 1 && size != 2 && size != 4 && size != 8) {
        MMIO_ERROR("shim_read: invalid size %u\n", size);
        return SHIM_MMIO_INVALID_SIZE;
    }
    
    /* 查找MMIO区域 */
    region = shim_mmio_find_region(ctx, offset);
    if (!region) {
        MMIO_WARN("shim_read: no region found for offset 0x%llx\n", offset);
        return SHIM_MMIO_NOT_MAPPED;
    }
    
    /* 计算BAR内偏移 */
    bar_offset = offset - region->start;
    
    /* 更新统计信息 */
    atomic_inc(&ctx->stats.total_reads);
    ctx->stats.total_read_bytes += size;
    ctx->stats.last_access_time = jiffies;
    
    /* 记录访问 */
    shim_mmio_record_access(ctx, offset, size, SHIM_MMIO_READ, 0);
    
    /* 如果区域被拦截，进行特殊处理 */
    if (region->trapped) {
        atomic_inc(&ctx->stats.trapped_reads);
        
        MMIO_DEBUG("shim_read: trapped read from region '%s' at offset 0x%llx (size=%u)\n",
                   region->name, bar_offset, size);
        
        /* 根据寄存器类型进行特殊处理 */
        switch (region->type) {
        case SHIM_MMIO_REG_DOORBELL:
            /* Doorbell寄存器读取通常返回状态信息 */
            read_data = 0x00000001; /* 假设返回"就绪"状态 */
            break;
            
        case SHIM_MMIO_REG_STATUS:
            /* 状态寄存器读取 */
            read_data = 0x00000000; /* 假设返回"空闲"状态 */
            break;
            
        case SHIM_MMIO_REG_CONTROL:
            /* 控制寄存器读取 */
            read_data = 0x00000000; /* 返回当前控制值 */
            break;
            
        default:
            /* 未知寄存器类型，返回默认值 */
            read_data = 0xDEADBEEF;
            break;
        }
        
        /* 复制数据到用户缓冲区 */
        memcpy(data, &read_data, min(size, sizeof(read_data)));
        
        result = SHIM_MMIO_TRAPPED;
    } else {
        /* 非拦截区域，直接从物理MMIO读取 */
        /* 在实际实现中，这里应该访问真实的硬件MMIO */
        MMIO_DEBUG("shim_read: direct read from region '%s' at offset 0x%llx (size=%u)\n",
                   region->name, bar_offset, size);
        
        /* 模拟从硬件读取 */
        read_data = 0x12345678;
        memcpy(data, &read_data, min(size, sizeof(read_data)));
    }
    
    MMIO_DEBUG("shim_read: vGPU %s, offset 0x%llx, size %u, data 0x%x\n",
               ctx->vgpu ? ctx->vgpu->name : "unknown", offset, size, read_data);
    
    return result;
}

enum shim_mmio_result shim_write(struct shim_mmio_context *ctx, 
                                u64 offset, u32 size, const void *data)
{
    struct shim_mmio_region *region;
    enum shim_mmio_result result = SHIM_MMIO_SUCCESS;
    u64 bar_offset;
    u32 write_data = 0;
    
    if (!ctx || !data) {
        MMIO_ERROR("shim_write: invalid parameters\n");
        return SHIM_MMIO_ERROR;
    }
    
    if (size != 1 && size != 2 && size != 4 && size != 8) {
        MMIO_ERROR("shim_write: invalid size %u\n", size);
        return SHIM_MMIO_INVALID_SIZE;
    }
    
    /* 提取写入数据 */
    memcpy(&write_data, data, min(size, sizeof(write_data)));
    
    /* 查找MMIO区域 */
    region = shim_mmio_find_region(ctx, offset);
    if (!region) {
        MMIO_WARN("shim_write: no region found for offset 0x%llx\n", offset);
        return SHIM_MMIO_NOT_MAPPED;
    }
    
    /* 计算BAR内偏移 */
    bar_offset = offset - region->start;
    
    /* 更新统计信息 */
    atomic_inc(&ctx->stats.total_writes);
    ctx->stats.total_write_bytes += size;
    ctx->stats.last_access_time = jiffies;
    
    /* 记录访问 */
    shim_mmio_record_access(ctx, offset, size, SHIM_MMIO_WRITE, write_data);
    
    /* 如果区域被拦截，进行特殊处理 */
    if (region->trapped) {
        atomic_inc(&ctx->stats.trapped_writes);
        
        MMIO_DEBUG("shim_write: trapped write to region '%s' at offset 0x%llx (size=%u, data=0x%x)\n",
                   region->name, bar_offset, size, write_data);
        
        /* 根据寄存器类型进行特殊处理 */
        switch (region->type) {
        case SHIM_MMIO_REG_DOORBELL:
            /* 处理Doorbell写入 */
            result = shim_mmio_handle_doorbell_write(ctx, offset, data, size);
            if (result == SHIM_MMIO_SUCCESS) {
                atomic_inc(&ctx->stats.doorbell_hits);
            }
            break;
            
        case SHIM_MMIO_REG_CONTROL:
            /* 控制寄存器写入 */
            MMIO_INFO("shim_write: control register write: 0x%x\n", write_data);
            break;
            
        case SHIM_MMIO_REG_CONFIG:
            /* 配置寄存器写入 */
            MMIO_INFO("shim_write: config register write: 0x%x\n", write_data);
            break;
            
        default:
            /* 未知寄存器类型 */
            MMIO_WARN("shim_write: write to unknown register type %d\n", region->type);
            break;
        }
        
        result = SHIM_MMIO_TRAPPED;
    } else {
        /* 非拦截区域，直接写入物理MMIO */
        /* 在实际实现中，这里应该写入真实的硬件MMIO */
        MMIO_DEBUG("shim_write: direct write to region '%s' at offset 0x%llx (size=%u, data=0x%x)\n",
                   region->name, bar_offset, size, write_data);
        
        /* 模拟写入硬件 */
    }
    
    MMIO_DEBUG("shim_write: vGPU %s, offset 0x%llx, size %u, data 0x%x\n",
               ctx->vgpu ? ctx->vgpu->name : "unknown", offset, size, write_data);
    
    return result;
}

/* --- Doorbell检测和处理函数 --- */

int shim_mmio_set_doorbell(struct shim_mmio_context *ctx, u64 offset, u32 bar_index)
{
    if (!ctx) {
        MMIO_ERROR("shim_mmio_set_doorbell: invalid context\n");
        return -EINVAL;
    }
    
    if (bar_index >= SHIM_MMIO_MAX_BARS) {
        MMIO_ERROR("shim_mmio_set_doorbell: invalid bar index %u\n", bar_index);
        return -EINVAL;
    }
    
    mutex_lock(&ctx->lock);
    
    ctx->doorbell_offset = offset;
    ctx->doorbell_bar = bar_index;
    ctx->doorbell_detected = true;
    
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("shim_mmio_set_doorbell: doorbell set to offset 0x%llx in BAR %u\n",
              offset, bar_index);
    
    return 0;
}

int shim_mmio_detect_doorbell(struct shim_mmio_context *ctx)
{
    struct shim_mmio_access_pattern *pattern;
    int bkt;
    u64 best_offset = 0;
    u32 max_score = 0;
    
    if (!ctx) {
        MMIO_ERROR("shim_mmio_detect_doorbell: invalid context\n");
        return -EINVAL;
    }
    
    MMIO_INFO("shim_mmio_detect_doorbell: analyzing access patterns for doorbell detection\n");
    
    mutex_lock(&ctx->lock);
    
    /* 遍历所有访问模式，寻找可能的Doorbell模式 */
    hash_for_each(ctx->pattern_hash, bkt, pattern, hash) {
        u32 score = 0;
        
        /* Doorbell通常是写入频繁的寄存器 */
        if (pattern->write_count > pattern->read_count * 10) {
            score += pattern->write_count;
        }
        
        /* Doorbell通常有规律的访问间隔 */
        if (pattern->access_interval > 0 && pattern->access_interval < 1000000) { /* < 1ms */
            score += 50;
        }
        
        /* Doorbell通常是32位访问 */
        if (pattern->pattern_flags & 0x01) {
            score += 20;
        }
        
        if (score > max_score) {
            max_score = score;
            best_offset = pattern->offset;
        }
    }
    
    /* 如果找到足够高的分数，认为是Doorbell */
    if (max_score > ctx->adaptation_threshold) {
        ctx->doorbell_offset = best_offset;
        ctx->doorbell_detected = true;
        
        MMIO_INFO("shim_mmio_detect_doorbell: detected doorbell at offset 0x%llx (score=%u)\n",
                  best_offset, max_score);
        
        /* 更新寄存器类型 */
        shim_mmio_update_reg_type(ctx, best_offset, SHIM_MMIO_REG_DOORBELL);
        
        mutex_unlock(&ctx->lock);
        return 0;
    }
    
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("shim_mmio_detect_doorbell: no doorbell pattern detected\n");
    return -ENOENT;
}

int shim_mmio_handle_doorbell_write(struct shim_mmio_context *ctx, 
                                   u64 offset, const void *data, u32 size)
{
    u64 cmd_gpa = 0;
    int ret;
    
    if (!ctx || !data) {
        MMIO_ERROR("shim_mmio_handle_doorbell_write: invalid parameters\n");
        return -EINVAL;
    }
    
    /* 提取命令缓冲区地址 */
    if (size == 4) {
        cmd_gpa = *(const u32 *)data;
    } else if (size == 8) {
        cmd_gpa = *(const u64 *)data;
    } else {
        MMIO_ERROR("shim_mmio_handle_doorbell_write: invalid doorbell size %u\n", size);
        return -EINVAL;
    }
    
    MMIO_INFO("[MOCK] Guest submitted job at GPA: %llx\n", cmd_gpa);
    
    /* 在真实实现中，这里应该调用HAL接口提交作业 */
    if (ctx->vgpu && ctx->vgpu->hw_ctx) {
        ret = hal_submit_job(ctx->vgpu->hw_ctx, cmd_gpa);
        if (ret) {
            MMIO_ERROR("shim_mmio_handle_doorbell_write: failed to submit job, ret=%d\n", ret);
            return ret;
        }
        
        atomic_inc(&ctx->stats.submitted_jobs);
    } else {
        MMIO_WARN("shim_mmio_handle_doorbell_write: no valid hardware context available\n");
    }
    
    return SHIM_MMIO_SUCCESS;
}

/* --- 访问模式学习函数 --- */

void shim_mmio_record_access(struct shim_mmio_context *ctx, u64 offset, 
                             u32 size, enum shim_mmio_access_type type, u32 data)
{
    struct shim_mmio_access_record *record;
    u32 hash_key;
    
    if (!ctx || !ctx->learning_enabled) {
        return;
    }
    
    hash_key = hash_64(offset, SHIM_MMIO_ACCESS_HASH_BITS);
    
    mutex_lock(&ctx->lock);
    
    /* 查找或创建访问记录 */
    record = find_access_record(ctx, offset);
    if (!record) {
        record = kzalloc(sizeof(*record), GFP_KERNEL);
        if (!record) {
            mutex_unlock(&ctx->lock);
            return;
        }
        
        record->offset = offset;
        record->size = size;
        record->type = type;
        record->data = data;
        record->count = 1;
        record->timestamp = jiffies;
        hash_add(ctx->access_hash, &record->hash, hash_key);
    } else {
        record->count++;
        record->timestamp = jiffies;
    }
    
    /* 更新访问统计 */
    update_access_stats(ctx, offset, size, type);
    
    /* 如果启用自适应，分析访问模式 */
    if (ctx->adaptive_enabled) {
        analyze_doorbell_pattern(ctx, offset);
    }
    
    mutex_unlock(&ctx->lock);
}

int shim_mmio_analyze_patterns(struct shim_mmio_context *ctx)
{
    struct shim_mmio_access_record *record;
    struct shim_mmio_access_pattern *pattern;
    int bkt;
    
    if (!ctx) {
        MMIO_ERROR("shim_mmio_analyze_patterns: invalid context\n");
        return -EINVAL;
    }
    
    MMIO_INFO("shim_mmio_analyze_patterns: analyzing access patterns\n");
    
    mutex_lock(&ctx->lock);
    
    /* 遍历所有访问记录，生成访问模式 */
    hash_for_each(ctx->access_hash, bkt, record, hash) {
        /* 查找或创建访问模式 */
        pattern = find_access_pattern(ctx, record->offset);
        if (!pattern) {
            pattern = kzalloc(sizeof(*pattern), GFP_KERNEL);
            if (!pattern) {
                continue;
            }
            
            pattern->offset = record->offset;
            pattern->type = SHIM_MMIO_REG_UNKNOWN;
            pattern->read_count = 0;
            pattern->write_count = 0;
            pattern->last_access_time = record->timestamp;
            pattern->access_interval = 0;
            pattern->pattern_flags = 0;
            
            hash_add(ctx->pattern_hash, &pattern->hash, 
                     hash_64(record->offset, SHIM_MMIO_ACCESS_HASH_BITS));
        }
        
        /* 更新模式统计 */
        if (record->type == SHIM_MMIO_READ) {
            pattern->read_count += record->count;
        } else if (record->type == SHIM_MMIO_WRITE) {
            pattern->write_count += record->count;
        }
        
        /* 更新访问间隔 */
        if (pattern->last_access_time < record->timestamp) {
            u64 interval = record->timestamp - pattern->last_access_time;
            pattern->access_interval = (pattern->access_interval + interval) / 2;
            pattern->last_access_time = record->timestamp;
        }
        
        /* 更新模式标志 */
        if (record->size == 4) {
            pattern->pattern_flags |= 0x01; /* 32位访问 */
        } else if (record->size == 8) {
            pattern->pattern_flags |= 0x02; /* 64位访问 */
        }
        
        /* 更新模式置信度 */
        update_pattern_confidence(pattern);
    }
    
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("shim_mmio_analyze_patterns: pattern analysis complete\n");
    
    return 0;
}

int shim_mmio_update_reg_type(struct shim_mmio_context *ctx, u64 offset, 
                             enum shim_mmio_reg_type type)
{
    struct shim_mmio_region *region;
    struct shim_mmio_access_pattern *pattern;
    
    if (!ctx) {
        MMIO_ERROR("shim_mmio_update_reg_type: invalid context\n");
        return -EINVAL;
    }
    
    mutex_lock(&ctx->lock);
    
    /* 更新区域类型 */
    region = shim_mmio_find_region(ctx, offset);
    if (region) {
        MMIO_INFO("shim_mmio_update_reg_type: updating region '%s' type from %d to %d\n",
                  region->name, region->type, type);
        region->type = type;
        region->trapped = (type != SHIM_MMIO_REG_UNKNOWN);
    }
    
    /* 更新模式类型 */
    pattern = find_access_pattern(ctx, offset);
    if (pattern) {
        MMIO_INFO("shim_mmio_update_reg_type: updating pattern at 0x%llx type from %d to %d\n",
                  offset, pattern->type, type);
        pattern->type = type;
    }
    
    mutex_unlock(&ctx->lock);
    
    return 0;
}

/* --- 统计和调试函数 --- */

int shim_mmio_get_stats(struct shim_mmio_context *ctx, struct shim_mmio_stats *stats)
{
    if (!ctx || !stats) {
        MMIO_ERROR("shim_mmio_get_stats: invalid parameters\n");
        return -EINVAL;
    }
    
    mutex_lock(&ctx->lock);
    
    stats->total_reads = ctx->stats.total_reads;
    stats->total_writes = ctx->stats.total_writes;
    stats->trapped_reads = ctx->stats.trapped_reads;
    stats->trapped_writes = ctx->stats.trapped_writes;
    stats->doorbell_hits = ctx->stats.doorbell_hits;
    stats->submitted_jobs = ctx->stats.submitted_jobs;
    stats->total_read_bytes = ctx->stats.total_read_bytes;
    stats->total_write_bytes = ctx->stats.total_write_bytes;
    stats->first_access_time = ctx->stats.first_access_time;
    stats->last_access_time = ctx->stats.last_access_time;
    
    mutex_unlock(&ctx->lock);
    
    return 0;
}

int shim_mmio_reset_stats(struct shim_mmio_context *ctx)
{
    if (!ctx) {
        MMIO_ERROR("shim_mmio_reset_stats: invalid context\n");
        return -EINVAL;
    }
    
    mutex_lock(&ctx->lock);
    
    atomic_set(&ctx->stats.total_reads, 0);
    atomic_set(&ctx->stats.total_writes, 0);
    atomic_set(&ctx->stats.trapped_reads, 0);
    atomic_set(&ctx->stats.trapped_writes, 0);
    atomic_set(&ctx->stats.doorbell_hits, 0);
    atomic_set(&ctx->stats.submitted_jobs, 0);
    ctx->stats.total_read_bytes = 0;
    ctx->stats.total_write_bytes = 0;
    ctx->stats.first_access_time = jiffies;
    ctx->stats.last_access_time = jiffies;
    
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("shim_mmio_reset_stats: statistics reset\n");
    
    return 0;
}

void shim_mmio_dump_regions(struct shim_mmio_context *ctx)
{
    struct shim_mmio_region *region;
    
    if (!ctx) {
        MMIO_ERROR("shim_mmio_dump_regions: invalid context\n");
        return;
    }
    
    MMIO_INFO("shim_mmio_dump_regions: MMIO regions for vGPU %s\n",
              ctx->vgpu ? ctx->vgpu->name : "unknown");
    MMIO_INFO("  Start      | End        | Size       | BAR | Type | Trapped | Name\n");
    MMIO_INFO("  -----------+------------+------------+-----+------+---------+----------------\n");
    
    mutex_lock(&ctx->lock);
    
    list_for_each_entry(region, &ctx->region_list, list) {
        MMIO_INFO("  0x%08llx | 0x%08llx | 0x%08llx | %3u | %4u | %7s | %s\n",
                  region->start, region->end, region->size, 
                  region->bar_index, region->type,
                  region->trapped ? "Yes" : "No", region->name);
    }
    
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("Total active regions: %u\n", ctx->active_regions);
}

void shim_mmio_dump_patterns(struct shim_mmio_context *ctx)
{
    struct shim_mmio_access_pattern *pattern;
    int bkt;
    
    if (!ctx) {
        MMIO_ERROR("shim_mmio_dump_patterns: invalid context\n");
        return;
    }
    
    MMIO_INFO("shim_mmio_dump_patterns: Access patterns for vGPU %s\n",
              ctx->vgpu ? ctx->vgpu->name : "unknown");
    MMIO_INFO("  Offset     | Type | Reads | Writes | Interval | Flags | Confidence\n");
    MMIO_INFO("  -----------+------+-------+--------+----------+-------+------------\n");
    
    mutex_lock(&ctx->lock);
    
    hash_for_each(ctx->pattern_hash, bkt, pattern, hash) {
        u32 confidence = (pattern->pattern_flags >> 8) & 0xFF;
        
        MMIO_INFO("  0x%08llx | %4u | %5u | %6u | %8llu | 0x%02x | %3u%%\n",
                  pattern->offset, pattern->type, pattern->read_count, pattern->write_count,
                  pattern->access_interval, pattern->pattern_flags & 0xFF, confidence);
    }
    
    mutex_unlock(&ctx->lock);
}

/* --- 自适应配置函数 --- */

int shim_mmio_set_adaptive(struct shim_mmio_context *ctx, bool enabled)
{
    if (!ctx) {
        MMIO_ERROR("shim_mmio_set_adaptive: invalid context\n");
        return -EINVAL;
    }
    
    mutex_lock(&ctx->lock);
    ctx->adaptive_enabled = enabled;
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("shim_mmio_set_adaptive: adaptive learning %s\n", 
              enabled ? "enabled" : "disabled");
    
    return 0;
}

int shim_mmio_set_adaptive_params(struct shim_mmio_context *ctx, 
                                 u32 threshold, u32 confidence)
{
    if (!ctx) {
        MMIO_ERROR("shim_mmio_set_adaptive_params: invalid context\n");
        return -EINVAL;
    }
    
    if (threshold == 0 || confidence > 100) {
        MMIO_ERROR("shim_mmio_set_adaptive_params: invalid parameters\n");
        return -EINVAL;
    }
    
    mutex_lock(&ctx->lock);
    ctx->adaptation_threshold = threshold;
    ctx->pattern_confidence = confidence;
    mutex_unlock(&ctx->lock);
    
    MMIO_INFO("shim_mmio_set_adaptive_params: threshold=%u, confidence=%u\n",
              threshold, confidence);
    
    return 0;
}

int shim_mmio_apply_adaptive_config(struct shim_mmio_context *ctx)
{
    int ret;
    
    if (!ctx) {
        MMIO_ERROR("shim_mmio_apply_adaptive_config: invalid context\n");
        return -EINVAL;
    }
    
    MMIO_INFO("shim_mmio_apply_adaptive_config: applying adaptive configuration\n");
    
    /* 分析访问模式 */
    ret = shim_mmio_analyze_patterns(ctx);
    if (ret) {
        MMIO_ERROR("shim_mmio_apply_adaptive_config: failed to analyze patterns, ret=%d\n", ret);
        return ret;
    }
    
    /* 检测Doorbell */
    ret = shim_mmio_detect_doorbell(ctx);
    if (ret && ret != -ENOENT) {
        MMIO_ERROR("shim_mmio_apply_adaptive_config: failed to detect doorbell, ret=%d\n", ret);
        return ret;
    }
    
    MMIO_INFO("shim_mmio_apply_adaptive_config: adaptive configuration applied\n");
    
    return 0;
}

/* --- 内部辅助函数实现 --- */

static struct shim_mmio_access_record *find_access_record(
    struct shim_mmio_context *ctx, u64 offset)
{
    struct shim_mmio_access_record *record;
    u32 hash_key = hash_64(offset, SHIM_MMIO_ACCESS_HASH_BITS);
    
    hash_for_each_possible(ctx->access_hash, record, hash, hash_key) {
        if (record->offset == offset) {
            return record;
        }
    }
    
    return NULL;
}

static struct shim_mmio_access_pattern *find_access_pattern(
    struct shim_mmio_context *ctx, u64 offset)
{
    struct shim_mmio_access_pattern *pattern;
    u32 hash_key = hash_64(offset, SHIM_MMIO_ACCESS_HASH_BITS);
    
    hash_for_each_possible(ctx->pattern_hash, pattern, hash, hash_key) {
        if (pattern->offset == offset) {
            return pattern;
        }
    }
    
    return NULL;
}

static void update_access_stats(struct shim_mmio_context *ctx, u64 offset, 
                               u32 size, enum shim_mmio_access_type type)
{
    struct shim_mmio_access_pattern *pattern;
    
    /* 查找或创建访问模式 */
    pattern = find_access_pattern(ctx, offset);
    if (!pattern) {
        pattern = kzalloc(sizeof(*pattern), GFP_KERNEL);
        if (!pattern) {
            return;
        }
        
        pattern->offset = offset;
        pattern->type = SHIM_MMIO_REG_UNKNOWN;
        pattern->read_count = 0;
        pattern->write_count = 0;
        pattern->last_access_time = jiffies;
        pattern->access_interval = 0;
        pattern->pattern_flags = 0;
        
        hash_add(ctx->pattern_hash, &pattern->hash, 
                 hash_64(offset, SHIM_MMIO_ACCESS_HASH_BITS));
    }
    
    /* 更新统计 */
    if (type == SHIM_MMIO_READ) {
        pattern->read_count++;
    } else if (type == SHIM_MMIO_WRITE) {
        pattern->write_count++;
    }
    
    /* 更新访问间隔 */
    if (pattern->last_access_time < jiffies) {
        u64 interval = jiffies - pattern->last_access_time;
        pattern->access_interval = (pattern->access_interval + interval) / 2;
        pattern->last_access_time = jiffies;
    }
    
    /* 更新模式标志 */
    if (size == 4) {
        pattern->pattern_flags |= 0x01; /* 32位访问 */
    } else if (size == 8) {
        pattern->pattern_flags |= 0x02; /* 64位访问 */
    }
    
    /* 更新模式置信度 */
    update_pattern_confidence(pattern);
}

static int analyze_doorbell_pattern(struct shim_mmio_context *ctx, u64 offset)
{
    struct shim_mmio_access_pattern *pattern;
    
    pattern = find_access_pattern(ctx, offset);
    if (!pattern) {
        return -ENOENT;
    }
    
    /* Doorbell模式判断标准：
     * 1. 写入次数远大于读取次数
     * 2. 访问间隔相对规律
     * 3. 通常为32位访问
     */
    if (pattern->write_count > pattern->read_count * 10 &&
        (pattern->pattern_flags & 0x01) && /* 32位访问 */
        pattern->access_interval > 0 && pattern->access_interval < 1000000) { /* < 1ms */
        
        u32 confidence = (pattern->pattern_flags >> 8) & 0xFF;
        
        if (confidence >= ctx->pattern_confidence) {
            MMIO_INFO("analyze_doorbell_pattern: detected doorbell pattern at 0x%llx (confidence=%u%%)\n",
                      offset, confidence);
            
            return shim_mmio_update_reg_type(ctx, offset, SHIM_MMIO_REG_DOORBELL);
        }
    }
    
    return 0;
}

static void update_pattern_confidence(struct shim_mmio_access_pattern *pattern)
{
    u32 total_accesses = pattern->read_count + pattern->write_count;
    u32 confidence = 0;
    
    if (total_accesses < 10) {
        confidence = 0;
    } else if (total_accesses < 100) {
        confidence = 25;
    } else if (total_accesses < 1000) {
        confidence = 50;
    } else if (total_accesses < 10000) {
        confidence = 75;
    } else {
        confidence = 90;
    }
    
    /* 根据访问模式调整置信度 */
    if (pattern->write_count > pattern->read_count * 10) {
        confidence += 10; /* 可能是Doorbell */
    }
    
    if (pattern->access_interval > 0 && pattern->access_interval < 1000000) {
        confidence += 5; /* 有规律的访问 */
    }
    
    /* 限制置信度范围 */
    confidence = min(confidence, 100);
    
    /* 更新模式标志中的置信度 */
    pattern->pattern_flags = (pattern->pattern_flags & 0x00FF) | (confidence << 8);
}

/* 模块信息 */
MODULE_AUTHOR("vGPU-Shim-Mdev Development Team");
MODULE_DESCRIPTION("MMIO Interception Mechanism for vGPU-Shim-Mdev");
MODULE_LICENSE("GPL v2");
MODULE_VERSION("1.0");

/* --- mdev接口适配函数实现 --- */

ssize_t shim_mmio_read(struct mdev_device *mdev, char __user *buf,
                     size_t count, loff_t *ppos)
{
    struct shim_vgpu_dev *vgpu;
    struct shim_mmio_context *ctx;
    enum shim_mmio_result result;
    void *kern_buf;
    ssize_t ret = 0;
    
    if (!mdev || !buf || !ppos) {
        MMIO_ERROR("shim_mmio_read: invalid parameters\n");
        return -EINVAL;
    }
    
    /* 获取vGPU设备 */
    vgpu = dev_get_drvdata(mdev_dev(mdev));
    if (!vgpu) {
        MMIO_ERROR("shim_mmio_read: no vGPU device associated with mdev\n");
        return -ENODEV;
    }
    
    /* 获取MMIO上下文 */
    ctx = shim_mmio_get_context(vgpu);
    if (!ctx) {
        MMIO_ERROR("shim_mmio_read: failed to get MMIO context\n");
        return -ENODEV;
    }
    
    /* 分配内核缓冲区 */
    kern_buf = kzalloc(count, GFP_KERNEL);
    if (!kern_buf) {
        MMIO_ERROR("shim_mmio_read: failed to allocate kernel buffer\n");
        return -ENOMEM;
    }
    
    /* 执行MMIO读取 */
    result = shim_read(ctx, *ppos, count, kern_buf);
    if (result != SHIM_MMIO_SUCCESS) {
        MMIO_ERROR("shim_mmio_read: MMIO read failed, result=%d\n", result);
        kfree(kern_buf);
        return -EIO;
    }
    
    /* 复制到用户空间 */
    if (copy_to_user(buf, kern_buf, count)) {
        MMIO_ERROR("shim_mmio_read: failed to copy data to user space\n");
        kfree(kern_buf);
        return -EFAULT;
    }
    
    /* 更新位置 */
    *ppos += count;
    ret = count;
    
    kfree(kern_buf);
    
    MMIO_DEBUG("shim_mmio_read: read %zd bytes at pos %lld\n", count, *ppos - count);
    
    return ret;
}

ssize_t shim_mmio_write(struct mdev_device *mdev, const char __user *buf,
                      size_t count, loff_t *ppos)
{
    struct shim_vgpu_dev *vgpu;
    struct shim_mmio_context *ctx;
    enum shim_mmio_result result;
    void *kern_buf;
    ssize_t ret = 0;
    
    if (!mdev || !buf || !ppos) {
        MMIO_ERROR("shim_mmio_write: invalid parameters\n");
        return -EINVAL;
    }
    
    /* 获取vGPU设备 */
    vgpu = dev_get_drvdata(mdev_dev(mdev));
    if (!vgpu) {
        MMIO_ERROR("shim_mmio_write: no vGPU device associated with mdev\n");
        return -ENODEV;
    }
    
    /* 获取MMIO上下文 */
    ctx = shim_mmio_get_context(vgpu);
    if (!ctx) {
        MMIO_ERROR("shim_mmio_write: failed to get MMIO context\n");
        return -ENODEV;
    }
    
    /* 分配内核缓冲区 */
    kern_buf = kzalloc(count, GFP_KERNEL);
    if (!kern_buf) {
        MMIO_ERROR("shim_mmio_write: failed to allocate kernel buffer\n");
        return -ENOMEM;
    }
    
    /* 从用户空间复制 */
    if (copy_from_user(kern_buf, buf, count)) {
        MMIO_ERROR("shim_mmio_write: failed to copy data from user space\n");
        kfree(kern_buf);
        return -EFAULT;
    }
    
    /* 执行MMIO写入 */
    result = shim_write(ctx, *ppos, count, kern_buf);
    if (result != SHIM_MMIO_SUCCESS) {
        MMIO_ERROR("shim_mmio_write: MMIO write failed, result=%d\n", result);
        kfree(kern_buf);
        return -EIO;
    }
    
    /* 更新位置 */
    *ppos += count;
    ret = count;
    
    kfree(kern_buf);
    
    MMIO_DEBUG("shim_mmio_write: wrote %zd bytes at pos %lld\n", count, *ppos - count);
    
    return ret;
}

int shim_mmio_mmap(struct mdev_device *mdev, struct vm_area_struct *vma)
{
    struct shim_vgpu_dev *vgpu;
    unsigned long size = vma->vm_end - vma->vm_start;
    
    if (!mdev || !vma) {
        MMIO_ERROR("shim_mmio_mmap: invalid parameters\n");
        return -EINVAL;
    }
    
    /* 获取vGPU设备 */
    vgpu = dev_get_drvdata(mdev_dev(mdev));
    if (!vgpu) {
        MMIO_ERROR("shim_mmio_mmap: no vGPU device associated with mdev\n");
        return -ENODEV;
    }
    
    MMIO_INFO("shim_mmio_mmap: mmap request for vGPU %s, addr=0x%lx, size=0x%lx\n",
              vgpu->name, vma->vm_start, size);
    
    /* Phase 1 简单处理：允许mmap但不进行实际映射
     * 这样可以让Guest驱动认为mmap成功，避免初始化失败
     * 在真实实现中，这里应该设置适当的页表映射
     */
    vma->vm_page_prot = pgprot_noncached(vma->vm_page_prot);
    /* 在Linux 6.8中，使用remap_pfn_range进行映射 */
    /* 这里使用简单的实现，允许mmap操作 */
    vma->vm_ops = NULL; /* 使用默认操作 */
    
    /* 设置VM_IO标志以表示这是I/O映射 */
    vma->vm_flags |= VM_IO;
    /* 设置VM_DONTEXPAND标志防止扩展 */
    vma->vm_flags |= VM_DONTEXPAND;
    /* 设置VM_DONTDUMP标志防止核心转储 */
    vma->vm_flags |= VM_DONTDUMP;
    
    MMIO_INFO("shim_mmio_mmap: allowing mmap for Phase 1 (mock implementation)\n");
    return 0; /* 允许mmap操作 */
}