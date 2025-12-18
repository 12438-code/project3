/**
 * @file shim_core.h
 * @brief vGPU-Shim-Mdev 核心数据结构定义
 * 
 * 本文件定义了vGPU-Shim-Mdev项目的核心数据结构，包括vGPU设备结构体、
 * 主设备结构体以及相关的常量定义和函数声明。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#ifndef _SHIM_CORE_H_
#define _SHIM_CORE_H_

#include <linux/module.h>
#include <linux/mdev.h>
#include <linux/pci.h>
#include <linux/mutex.h>
#include <linux/types.h>
#include <linux/atomic.h>
#include "hal_interface.h"

/* 版本信息 */
#define VGPU_SHIM_VERSION_MAJOR  1
#define VGPU_SHIM_VERSION_MINOR  0
#define VGPU_SHIM_VERSION_PATCH  0

/* 错误码定义 */
#define VGPU_SUCCESS              0
#define VGPU_ERROR_INVAL         -1
#define VGPU_ERROR_NOMEM         -2
#define VGPU_ERROR_BUSY          -3
#define VGPU_ERROR_IO            -4
#define VGPU_ERROR_TIMEOUT       -5
#define VGPU_ERROR_NOT_SUPPORTED -6
#define VGPU_ERROR_PERMISSION    -7

/* 日志宏定义 */
#define VGPU_DEBUG(fmt, ...)   pr_debug("[VGPU] " fmt, ##__VA_ARGS__)
#define VGPU_INFO(fmt, ...)    pr_info("[VGPU] " fmt, ##__VA_ARGS__)
#define VGPU_WARN(fmt, ...)    pr_warn("[VGPU] " fmt, ##__VA_ARGS__)
#define VGPU_ERROR(fmt, ...)   pr_err("[VGPU] " fmt, ##__VA_ARGS__)

/* vGPU设备状态枚举 */
enum vgpu_state {
    VGPU_STATE_UNINITIALIZED = 0,    /**< 未初始化状态 */
    VGPU_STATE_INITIALIZED = 1,     /**< 已初始化状态 */
    VGPU_STATE_ACTIVE = 2,          /**< 激活状态 */
    VGPU_STATE_SUSPENDED = 3,       /**< 暂停状态 */
    VGPU_STATE_ERROR = 4,           /**< 错误状态 */
};

/* vGPU资源统计结构体 */
struct vgpu_resource_stats {
    size_t memory_usage;             /**< 内存使用量 */
    u32 context_count;               /**< 上下文数量 */
    u32 active_mappings;             /**< 活跃映射数量 */
    u32 pending_jobs;                /**< 待处理作业数量 */
};

/* vGPU设备状态结构体 */
struct vgpu_device_state {
    enum vgpu_state current_state;   /**< 当前状态 */
    atomic_t active_jobs;            /**< 活跃作业数 */
    u64 allocated_memory;            /**< 已分配内存 */
    u32 active_bar_mappings;         /**< 活跃BAR映射数 */
    unsigned long last_activity;     /**< 最后活动时间 */
};

/* vGPU性能统计结构体 */
struct vgpu_performance_stats {
    atomic_t mmio_reads;             /**< MMIO读取次数 */
    atomic_t mmio_writes;            /**< MMIO写入次数 */
    atomic_t trapped_accesses;       /**< 拦截访问次数 */
    atomic_t submitted_jobs;         /**< 提交作业数 */
    atomic_t completed_jobs;         /**< 完成作业数 */
    u64 total_processing_time;       /**< 总处理时间 */
};

/* BAR信息结构体 */
struct vgpu_bar_info {
    resource_size_t size;            /**< BAR大小 */
    u32 flags;                       /**< BAR标志 */
    void __iomem *mapped_addr;       /**< 映射地址 */
    u64 guest_phys_addr;             /**< Guest物理地址 */
    bool active;                     /**< 是否激活 */
};

/* vGPU设备结构体 */
struct shim_vgpu_dev {
    struct mdev_device *mdev;        /**< 指回VFIO mdev对象的指针 */
    struct device *dev;              /**< 设备指针 */
    struct list_head list;            /**< 链表节点 */
    struct kobject *kobj;            /**< sysfs kobject */
    
    /* 虚拟PCI状态 */
    u8 pci_config[256];              /**< 虚拟配置空间缓存 */
    struct mutex lock;               /**< 设备锁 */
    
    /* 物理资源映射 (由HAL返回) */
    hal_ctx_t hw_ctx;                /**< 绑定的物理上下文 */
    hal_gem_t vram_obj;              /**< 绑定的物理显存对象 */
    u64 vram_base_hpa;               /**< 显存物理基地址 */
    
    /* MMIO映射信息 */
    void __iomem *mmio_base;         /**< MMIO基地址 */
    resource_size_t mmio_size;       /**< MMIO大小 */
    
    /* BAR映射信息 */
    struct vgpu_bar_info bars[6];     /**< BAR信息数组 */
    u32 active_bars;                 /**< 激活的BAR位掩码 */
    
    /* 状态信息 */
    enum vgpu_state state;           /**< 设备状态 */
    bool active;                     /**< 设备是否激活 */
    atomic_t ref_count;              /**< 引用计数 */
    
    /* 统计信息 */
    struct vgpu_device_state dev_state; /**< 设备状态 */
    struct vgpu_performance_stats perf_stats; /**< 性能统计 */
    struct vgpu_resource_stats resource_stats; /**< 资源统计 */
    
    /* 调试信息 */
    char name[32];                   /**< 设备名称 */
    u32 instance_id;                 /**< 实例ID */
};

/* 主设备结构体 */
struct vgpu_shim_dev {
    struct device *dev;              /**< 主设备 */
    struct pci_dev *pdev;            /**< 物理PCI设备 */
    struct mdev_parent_ops *parent_ops; /**< mdev父操作 */
    
    /* 设备管理 */
    struct list_head vgpu_list;     /**< vGPU设备列表 */
    struct mutex vgpu_lock;          /**< vGPU列表锁 */
    
    /* 资源管理 */
    struct resource *mmio_res;       /**< MMIO资源 */
    struct resource *vram_res;       /**< 显存资源 */
    
    /* 统计信息 */
    atomic_t vgpu_count;             /**< 当前vGPU数量 */
    u32 max_vgpu_count;              /**< 最大vGPU数量 */
    
    /* HAL状态 */
    enum hal_mode hal_mode;          /**< 当前HAL模式 */
    struct hal_state *hal_state;     /**< HAL状态指针 */
};

/* 核心函数声明 */
int vgpu_shim_core_init(void);
void vgpu_shim_core_exit(void);

/* HAL初始化和清理函数 */
int vgpu_shim_init_hal(void);
void vgpu_shim_cleanup_hal(void);

/* 子系统初始化和清理函数 */
int vgpu_shim_init_subsystems(void);
void vgpu_shim_cleanup_subsystems(void);

/* vGPU设备管理函数 */
struct shim_vgpu_dev *alloc_vgpu_device(void);
void free_vgpu_device(struct shim_vgpu_dev *vgpu);
int init_vgpu_device(struct shim_vgpu_dev *vgpu, struct mdev_device *mdev);
void cleanup_vgpu_device(struct shim_vgpu_dev *vgpu);

/* 生命周期管理函数 */
int shim_create(struct kobject *kobj, struct mdev_device *mdev);
int shim_remove(struct mdev_device *mdev);
int shim_open(struct mdev_device *mdev);
void shim_release(struct mdev_device *mdev);

/* 设备状态管理函数 */
int vgpu_device_start(struct shim_vgpu_dev *vgpu);
int vgpu_device_stop(struct shim_vgpu_dev *vgpu);
int vgpu_device_reset(struct shim_vgpu_dev *vgpu);
int vgpu_device_get_state(struct shim_vgpu_dev *vgpu, struct vgpu_device_state *state);
void vgpu_device_notify_state_change(struct shim_vgpu_dev *vgpu, enum vgpu_state new_state);

/* 资源管理函数 */
int vgpu_alloc_resources(struct shim_vgpu_dev *vgpu);
void vgpu_free_resources(struct shim_vgpu_dev *vgpu);
int vgpu_get_resource_usage(struct shim_vgpu_dev *vgpu, struct vgpu_resource_stats *stats);

/* BAR管理函数 */
int init_vgpu_bars(struct shim_vgpu_dev *vgpu);
void cleanup_vgpu_bars(struct shim_vgpu_dev *vgpu);
int map_vgpu_bar(struct shim_vgpu_dev *vgpu, int bar_num);
void unmap_vgpu_bar(struct shim_vgpu_dev *vgpu, int bar_num);
struct vgpu_bar_info *get_vgpu_bar_info(struct shim_vgpu_dev *vgpu, int bar_num);

/* 调试和诊断函数 */
void dump_vgpu_device(struct shim_vgpu_dev *vgpu);
void reset_vgpu_stats(struct shim_vgpu_dev *vgpu);
int get_vgpu_performance_stats(struct shim_vgpu_dev *vgpu, struct vgpu_performance_stats *stats);

/* 主设备管理函数 */
int init_vgpu_shim_dev(struct pci_dev *pdev);
void cleanup_vgpu_shim_dev(struct vgpu_shim_dev *shim_dev);
struct shim_vgpu_dev *find_vgpu_by_instance(struct vgpu_shim_dev *shim_dev, u32 instance_id);

#endif /* _SHIM_CORE_H_ */