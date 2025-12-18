/**
 * @file hal_interface.h
 * @brief vGPU-Shim-Mdev 硬件抽象层接口定义
 * 
 * 本文件定义了vGPU-Shim-Mdev项目的硬件抽象层(HAL)接口。
 * HAL层用于隔离底层驱动差异，提供统一的资源操作接口。
 * 在Phase 1阶段，这些接口由hal_mock.c提供Mock实现。
 * 在Phase 2阶段，将替换为真实硬件驱动接口。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#ifndef _HAL_INTERFACE_H_
#define _HAL_INTERFACE_H_

#include <linux/types.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/stddef.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/atomic.h>

/* 前向声明 */
struct shim_vgpu_dev;

/* --- 类型定义 (Opaque Types) --- */
/**
 * @brief 硬件上下文句柄
 *
 * 用于标识独立的硬件上下文，支持时分复用和计算隔离。
 * 在Mock实现中使用固定句柄值(如0xCAFE)模拟。
 */
typedef void* hal_ctx_t;

/**
 * @brief 显存对象句柄
 *
 * 用于标识显存分配对象，支持资源切片和DMA地址映射。
 * 在Mock实现中使用简单的内存分配模拟。
 */
typedef void* hal_gem_t;

/* HAL模式枚举 */
enum hal_mode {
    HAL_MODE_MOCK = 0,      /**< Mock模式 - 用于Phase 1开发测试 */
    HAL_MODE_REAL = 1,      /**< 真实模式 - 用于Phase 2生产环境 */
};

/* HAL状态结构体 */
struct hal_state {
    enum hal_mode current_mode;    /**< 当前HAL模式 */
    const char *version;           /**< HAL版本信息 */
    const char *vendor_name;       /**< 厂商名称 */
    u32 supported_features;       /**< 支持的功能特性位掩码 */
};

/* HAL统计信息结构体 */
struct hal_stats {
    u32 total_gem_allocations;     /**< 总显存分配次数 */
    u32 total_context_creations;   /**< 总上下文创建次数 */
    u32 total_job_submissions;     /**< 总作业提交次数 */
    u32 total_display_operations;  /**< 总显示操作次数 */
    u64 allocated_memory_bytes;    /**< 已分配内存字节数 */
    u64 active_contexts;           /**< 当前活跃上下文数 */
};

/* 显示平面信息结构体 */
struct hal_plane_info {
    int plane_id;                   /**< 平面ID */
    u32 width;                      /**< 平面宽度 */
    u32 height;                     /**< 平面高度 */
    u32 format;                     /**< 像素格式 */
    hal_gem_t bound_gem;            /**< 绑定的显存对象 */
    bool enabled;                   /**< 是否启用 */
};

/* 显示模式结构体 */
struct hal_display_mode {
    u32 width;                      /**< 显示宽度 */
    u32 height;                     /**< 显示高度 */
    u32 refresh_rate;               /**< 刷新率(Hz) */
    u32 pixel_format;               /**< 像素格式 */
};

/* 作业状态结构体 */
struct hal_job_status {
    u64 job_id;                     /**< 作业ID */
    int status;                     /**< 作业状态(0=成功, <0=错误) */
    u32 completion_percentage;     /**< 完成百分比 */
    u64 elapsed_time_ms;            /**< 已用时间(毫秒) */
};

/* --- 1. 显存管理 (Resource Slicing) --- */

/**
 * @brief 分配显存对象
 * 
 * 在Host端申请物理显存，用于切分给Guest使用。
 * 在Mock实现中使用简单的内存分配模拟。
 * 
 * @param size 要分配的显存大小(字节)
 * @return 成功返回显存对象句柄，失败返回NULL
 */
hal_gem_t hal_alloc_gem(size_t size);

/**
 * @brief 获取显存对象的DMA地址
 * 
 * 获取GEM对象的物理地址或IOMMU映射地址，用于填充页表。
 * 在Mock实现中返回模拟的物理地址。
 * 
 * @param gem 显存对象句柄
 * @return 成功返回DMA地址，失败返回0
 */
u64 hal_gem_get_dma_addr(hal_gem_t gem);

/**
 * @brief 释放显存对象
 * 
 * 释放之前分配的显存对象。
 * 在Mock实现中释放模拟的内存。
 * 
 * @param gem 显存对象句柄
 */
void hal_free_gem(hal_gem_t gem);

/**
 * @brief 映射显存到Guest
 * 
 * 将显存对象映射到Guest的物理地址空间。
 * 
 * @param gem 显存对象句柄
 * @param gpa Guest物理地址
 * @param size 映射大小
 * @return 成功返回0，失败返回负错误码
 */
int hal_map_vram_to_guest(hal_gem_t gem, u64 gpa, size_t size);

/**
 * @brief 取消映射Guest显存
 * 
 * 取消之前映射到Guest地址空间的显存。
 * 
 * @param gem 显存对象句柄
 * @param gpa Guest物理地址
 */
void hal_unmap_vram_from_guest(hal_gem_t gem, u64 gpa);

/* --- 2. 上下文管理 (Compute Isolation) --- */

/**
 * @brief 创建硬件上下文
 * 
 * 创建独立的硬件上下文，用于时分复用和计算隔离。
 * 在Mock实现中返回固定句柄值(如0xCAFE)。
 * 
 * @return 成功返回上下文句柄，失败返回NULL
 */
hal_ctx_t hal_create_context(void);

/**
 * @brief 销毁硬件上下文
 * 
 * 销毁之前创建的硬件上下文，释放相关资源。
 * 
 * @param ctx 硬件上下文句柄
 */
void hal_destroy_context(hal_ctx_t ctx);

/**
 * @brief 绑定上下文到vGPU
 * 
 * 将硬件上下文绑定到特定的vGPU设备。
 * 
 * @param ctx 硬件上下文句柄
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int hal_bind_context(hal_ctx_t ctx, struct shim_vgpu_dev *vgpu);

/**
 * @brief 解绑上下文
 * 
 * 解除硬件上下文与vGPU的绑定关系。
 * 
 * @param ctx 硬件上下文句柄
 */
void hal_unbind_context(hal_ctx_t ctx);

/**
 * @brief 切换上下文
 * 
 * 在两个硬件上下文之间进行切换。
 * 
 * @param old_ctx 当前上下文句柄
 * @param new_ctx 目标上下文句柄
 * @return 成功返回0，失败返回负错误码
 */
int hal_switch_context(hal_ctx_t old_ctx, hal_ctx_t new_ctx);

/* --- 3. 指令流提交 (Command Submission) --- */

/**
 * @brief 提交作业
 * 
 * 向硬件提交指令流，实现Doorbell Forwarding。
 * 
 * @param ctx 目标硬件上下文
 * @param cmd_gpa Guest写入的指令缓冲物理地址
 * @return 成功返回0，失败返回负错误码
 */
int hal_submit_job(hal_ctx_t ctx, u64 cmd_gpa);

/**
 * @brief 异步提交作业
 * 
 * 异步提交作业，完成后通过回调函数通知。
 * 
 * @param ctx 目标硬件上下文
 * @param cmd_gpa Guest写入的指令缓冲物理地址
 * @param callback 完成回调函数
 * @param data 回调函数数据
 * @return 成功返回作业ID，失败返回负错误码
 */
int hal_submit_job_async(hal_ctx_t ctx, u64 cmd_gpa, 
                        void (*callback)(int status, void *data), void *data);

/**
 * @brief 取消作业
 * 
 * 取消已提交但尚未完成的作业。
 * 
 * @param ctx 硬件上下文句柄
 * @param job_id 作业ID
 * @return 成功返回0，失败返回负错误码
 */
int hal_cancel_job(hal_ctx_t ctx, u64 job_id);

/**
 * @brief 查询作业状态
 * 
 * 查询指定作业的执行状态。
 * 
 * @param ctx 硬件上下文句柄
 * @param job_id 作业ID
 * @param status 输出作业状态信息
 * @return 成功返回0，失败返回负错误码
 */
int hal_query_job_status(hal_ctx_t ctx, u64 job_id, struct hal_job_status *status);

/**
 * @brief 同步等待作业完成
 * 
 * 阻塞等待指定作业完成或超时。
 * 
 * @param ctx 硬件上下文句柄
 * @param job_id 作业ID
 * @param timeout_ms 超时时间(毫秒)，0表示无限等待
 * @return 成功返回0，失败返回负错误码
 */
int hal_wait_job_completion(hal_ctx_t ctx, u64 job_id, u32 timeout_ms);

/* --- 4. 显示控制 (Display/KMS) --- */

/**
 * @brief 设置显示平面
 * 
 * 将指定显存对象绑定到物理屏幕的特定Plane。
 * 
 * @param plane_id 平面ID
 * @param gem 显存对象句柄
 * @return 成功返回0，失败返回负错误码
 */
int hal_set_display_plane(int plane_id, hal_gem_t gem);

/**
 * @brief 获取显示平面信息
 * 
 * 获取指定显示平面的详细信息。
 * 
 * @param plane_id 平面ID
 * @param info 输出平面信息
 * @return 成功返回0，失败返回负错误码
 */
int hal_get_display_plane_info(int plane_id, struct hal_plane_info *info);

/**
 * @brief 更新显示模式
 * 
 * 更新显示器的分辨率和刷新率等参数。
 * 
 * @param mode 新的显示模式
 * @return 成功返回0，失败返回负错误码
 */
int hal_update_display_mode(struct hal_display_mode *mode);

/**
 * @brief 启用/禁用显示输出
 * 
 * 控制指定显示输出的启用状态。
 * 
 * @param output_id 输出ID
 * @param enable true启用，false禁用
 * @return 成功返回0，失败返回负错误码
 */
int hal_enable_display_output(int output_id, bool enable);

/* --- 5. HAL管理接口 --- */

/**
 * @brief HAL初始化
 * 
 * 初始化HAL层，设置运行模式和参数。
 * 
 * @param mode HAL运行模式(MOCK/REAL)
 * @return 成功返回0，失败返回负错误码
 */
int hal_init(enum hal_mode mode);

/**
 * @brief HAL清理
 * 
 * 清理HAL层，释放所有资源。
 */
void hal_cleanup(void);

/**
 * @brief 获取HAL状态
 * 
 * 获取当前HAL层的运行状态信息。
 * 
 * @return HAL状态结构体指针
 */
const struct hal_state *hal_get_state(void);

/**
 * @brief 切换HAL模式
 * 
 * 在运行时切换HAL的运行模式。
 * 
 * @param mode 目标模式
 * @return 成功返回0，失败返回负错误码
 */
int hal_switch_mode(enum hal_mode mode);

/* --- 6. 调试和诊断接口 --- */

/**
 * @brief 获取HAL统计信息
 * 
 * 获取HAL层的运行统计信息，用于性能分析。
 * 
 * @param stats 输出统计信息
 * @return 成功返回0，失败返回负错误码
 */
int hal_get_stats(struct hal_stats *stats);

/**
 * @brief 重置HAL状态
 * 
 * 重置HAL层的状态，清理所有资源。
 * 
 * @return 成功返回0，失败返回负错误码
 */
int hal_reset(void);

#endif /* _HAL_INTERFACE_H_ */