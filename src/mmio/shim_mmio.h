/**
 * @file shim_mmio.h
 * @brief vGPU-Shim-Mdev MMIO拦截机制接口定义
 * 
 * 本文件定义了vGPU-Shim-Mdev项目的MMIO拦截机制接口，
 * 包括MMIO读写拦截、寄存器访问模式识别、Doorbell寄存器检测等。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#ifndef _SHIM_MMIO_H_
#define _SHIM_MMIO_H_

#include <linux/types.h>
#include <linux/mutex.h>
#include <linux/atomic.h>
#include <linux/list.h>
#include <linux/hashtable.h>
#include "../../include/shim_core.h"
#include "../../include/hal_interface.h"

/* MMIO相关常量定义 */
#define SHIM_MMIO_MAX_BARS          6       /**< 最大BAR数量 */
#define SHIM_MMIO_MAX_REGIONS       16      /**< 最大MMIO区域数量 */
#define SHIM_MMIO_DOORBELL_OFFSET   0x4000  /**< 默认Doorbell寄存器偏移 */
#define SHIM_MMIO_ACCESS_HASH_BITS  8       /**< 访问模式哈希表位数 */

/* MMIO访问类型枚举 */
enum shim_mmio_access_type {
    SHIM_MMIO_READ = 0,             /**< MMIO读取 */
    SHIM_MMIO_WRITE,                /**< MMIO写入 */
    SHIM_MMIO_ATOMIC,               /**< 原子操作 */
    SHIM_MMIO_MAX_TYPE
};

/* MMIO寄存器类型枚举 */
enum shim_mmio_reg_type {
    SHIM_MMIO_REG_UNKNOWN = 0,      /**< 未知寄存器 */
    SHIM_MMIO_REG_DOORBELL,         /**< Doorbell寄存器 */
    SHIM_MMIO_REG_STATUS,           /**< 状态寄存器 */
    SHIM_MMIO_REG_CONTROL,          /**< 控制寄存器 */
    SHIM_MMIO_REG_CONFIG,           /**< 配置寄存器 */
    SHIM_MMIO_REG_FIFO,             /**< FIFO寄存器 */
    SHIM_MMIO_REG_MAX_TYPE
};

/* MMIO访问结果枚举 */
enum shim_mmio_result {
    SHIM_MMIO_SUCCESS = 0,          /**< 访问成功 */
    SHIM_MMIO_ERROR = -1,           /**< 一般错误 */
    SHIM_MMIO_INVALID_OFFSET = -2, /**< 无效偏移 */
    SHIM_MMIO_INVALID_SIZE = -3,    /**< 无效大小 */
    SHIM_MMIO_ACCESS_DENIED = -4,   /**< 访问被拒绝 */
    SHIM_MMIO_NOT_MAPPED = -5,      /**< 区域未映射 */
    SHIM_MMIO_TRAPPED = -6,         /**< 访问被拦截 */
};

/* MMIO区域结构体 */
struct shim_mmio_region {
    u64 start;                      /**< 区域起始地址 */
    u64 end;                        /**< 区域结束地址 */
    u64 size;                       /**< 区域大小 */
    u32 bar_index;                  /**< 关联的BAR索引 */
    enum shim_mmio_reg_type type;   /**< 区域类型 */
    bool active;                     /**< 是否激活 */
    bool trapped;                   /**< 是否被拦截 */
    char name[32];                  /**< 区域名称 */
    struct list_head list;           /**< 链表节点 */
};

/* MMIO访问记录结构体 */
struct shim_mmio_access_record {
    u64 timestamp;                  /**< 访问时间戳 */
    u64 offset;                     /**< 访问偏移 */
    u32 size;                       /**< 访问大小 */
    enum shim_mmio_access_type type; /**< 访问类型 */
    u32 data;                       /**< 访问数据(低32位) */
    u64 count;                      /**< 访问次数 */
    struct hlist_node hash;         /**< 哈希表节点 */
};

/* MMIO访问模式结构体 */
struct shim_mmio_access_pattern {
    u64 offset;                     /**< 寄存器偏移 */
    enum shim_mmio_reg_type type;   /**< 识别的寄存器类型 */
    u32 read_count;                 /**< 读取次数 */
    u32 write_count;                /**< 写入次数 */
    u64 last_access_time;           /**< 最后访问时间 */
    u64 access_interval;            /**< 访问间隔(平均) */
    u32 pattern_flags;              /**< 模式标志 */
    struct hlist_node hash;         /**< 哈希表节点 */
};

/* MMIO统计信息结构体 */
struct shim_mmio_stats {
    atomic_t total_reads;            /**< 总读取次数 */
    atomic_t total_writes;          /**< 总写入次数 */
    atomic_t trapped_reads;          /**< 被拦截的读取次数 */
    atomic_t trapped_writes;         /**< 被拦截的写入次数 */
    atomic_t doorbell_hits;          /**< Doorbell命中次数 */
    atomic_t submitted_jobs;         /**< 提交的作业数 */
    u64 total_read_bytes;            /**< 总读取字节数 */
    u64 total_write_bytes;           /**< 总写入字节数 */
    u64 first_access_time;           /**< 首次访问时间 */
    u64 last_access_time;            /**< 最后访问时间 */
};

/* MMIO上下文结构体 */
struct shim_mmio_context {
    struct shim_vgpu_dev *vgpu;     /**< 关联的vGPU设备 */
    struct mutex lock;               /**< 上下文锁 */
    
    /* MMIO区域管理 */
    struct list_head region_list;    /**< MMIO区域列表 */
    u32 active_regions;              /**< 活跃区域数量 */
    
    /* 访问模式学习 */
    DECLARE_HASHTABLE(access_hash, SHIM_MMIO_ACCESS_HASH_BITS); /**< 访问记录哈希表 */
    DECLARE_HASHTABLE(pattern_hash, SHIM_MMIO_ACCESS_HASH_BITS); /**< 访问模式哈希表 */
    u32 learning_enabled;            /**< 是否启用学习 */
    
    /* Doorbell配置 */
    u64 doorbell_offset;             /**< Doorbell寄存器偏移 */
    u32 doorbell_bar;                /**< Doorbell所在BAR */
    bool doorbell_detected;          /**< 是否检测到Doorbell */
    
    /* 统计信息 */
    struct shim_mmio_stats stats;    /**< MMIO统计信息 */
    
    /* 调试信息 */
    bool debug_enabled;              /**< 是否启用调试 */
    u32 debug_level;                 /**< 调试级别 */
    
    /* 自适应配置 */
    bool adaptive_enabled;            /**< 是否启用自适应 */
    u32 adaptation_threshold;        /**< 自适应阈值 */
    u32 pattern_confidence;          /**< 模式置信度阈值 */
};

/* MMIO访问回调函数类型 */
typedef enum shim_mmio_result (*shim_mmio_read_cb_t)(
    struct shim_mmio_context *ctx,
    u64 offset,
    u32 size,
    void *data
);

typedef enum shim_mmio_result (*shim_mmio_write_cb_t)(
    struct shim_mmio_context *ctx,
    u64 offset,
    u32 size,
    const void *data
);

/* --- MMIO上下文管理函数 --- */

/**
 * @brief 初始化MMIO上下文
 * 
 * 初始化vGPU设备的MMIO拦截上下文。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回MMIO上下文指针，失败返回NULL
 */
struct shim_mmio_context *shim_mmio_init_context(struct shim_vgpu_dev *vgpu);

/**
 * @brief 清理MMIO上下文
 * 
 * 清理vGPU设备的MMIO拦截上下文，释放相关资源。
 * 
 * @param ctx MMIO上下文指针
 */
void shim_mmio_cleanup_context(struct shim_mmio_context *ctx);

/**
 * @brief 获取MMIO上下文
 * 
 * 从vGPU设备获取MMIO上下文。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回MMIO上下文指针，失败返回NULL
 */
struct shim_mmio_context *shim_mmio_get_context(struct shim_vgpu_dev *vgpu);

/* --- MMIO区域管理函数 --- */

/**
 * @brief 添加MMIO区域
 * 
 * 向MMIO上下文添加新的MMIO区域。
 * 
 * @param ctx MMIO上下文指针
 * @param start 区域起始地址
 * @param size 区域大小
 * @param bar_index 关联的BAR索引
 * @param type 区域类型
 * @param name 区域名称
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_add_region(struct shim_mmio_context *ctx, u64 start, u64 size, 
                        u32 bar_index, enum shim_mmio_reg_type type, const char *name);

/**
 * @brief 移除MMIO区域
 * 
 * 从MMIO上下文移除指定的MMIO区域。
 * 
 * @param ctx MMIO上下文指针
 * @param start 区域起始地址
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_remove_region(struct shim_mmio_context *ctx, u64 start);

/**
 * @brief 查找MMIO区域
 * 
 * 在MMIO上下文中查找包含指定偏移的MMIO区域。
 * 
 * @param ctx MMIO上下文指针
 * @param offset 偏移地址
 * @return 成功返回MMIO区域指针，失败返回NULL
 */
struct shim_mmio_region *shim_mmio_find_region(struct shim_mmio_context *ctx, u64 offset);

/* --- MMIO读写拦截函数 --- */

/**
 * @brief MMIO读取拦截回调
 * 
 * 处理Guest对MMIO的读取操作。
 * 
 * @param ctx MMIO上下文指针
 * @param offset 读取偏移
 * @param size 读取大小
 * @param data 读取数据缓冲区
 * @return 成功返回SHIM_MMIO_SUCCESS，失败返回负错误码
 */
enum shim_mmio_result shim_read(struct shim_mmio_context *ctx, 
                               u64 offset, u32 size, void *data);

/**
 * @brief MMIO写入拦截回调
 * 
 * 处理Guest对MMIO的写入操作。
 * 
 * @param ctx MMIO上下文指针
 * @param offset 写入偏移
 * @param size 写入大小
 * @param data 写入数据
 * @return 成功返回SHIM_MMIO_SUCCESS，失败返回负错误码
 */
enum shim_mmio_result shim_write(struct shim_mmio_context *ctx, 
                                u64 offset, u32 size, const void *data);

/* --- Doorbell检测和处理函数 --- */

/**
 * @brief 设置Doorbell寄存器
 * 
 * 配置Doorbell寄存器的偏移和BAR信息。
 * 
 * @param ctx MMIO上下文指针
 * @param offset Doorbell寄存器偏移
 * @param bar_index Doorbell所在BAR索引
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_set_doorbell(struct shim_mmio_context *ctx, u64 offset, u32 bar_index);

/**
 * @brief 检测Doorbell寄存器
 * 
 * 通过访问模式分析自动检测Doorbell寄存器。
 * 
 * @param ctx MMIO上下文指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_detect_doorbell(struct shim_mmio_context *ctx);

/**
 * @brief 处理Doorbell写入
 * 
 * 处理对Doorbell寄存器的写入操作，提取指令流并提交给HAL。
 * 
 * @param ctx MMIO上下文指针
 * @param offset 写入偏移
 * @param data 写入数据
 * @param size 写入大小
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_handle_doorbell_write(struct shim_mmio_context *ctx, 
                                   u64 offset, const void *data, u32 size);

/* --- 访问模式学习函数 --- */

/**
 * @brief 记录MMIO访问
 * 
 * 记录MMIO访问信息，用于模式学习。
 * 
 * @param ctx MMIO上下文指针
 * @param offset 访问偏移
 * @param size 访问大小
 * @param type 访问类型
 * @param data 访问数据
 */
void shim_mmio_record_access(struct shim_mmio_context *ctx, u64 offset, 
                             u32 size, enum shim_mmio_access_type type, u32 data);

/**
 * @brief 分析访问模式
 * 
 * 分析记录的访问模式，识别寄存器类型。
 * 
 * @param ctx MMIO上下文指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_analyze_patterns(struct shim_mmio_context *ctx);

/**
 * @brief 更新寄存器类型
 * 
 * 根据访问模式更新寄存器类型。
 * 
 * @param ctx MMIO上下文指针
 * @param offset 寄存器偏移
 * @param type 新的寄存器类型
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_update_reg_type(struct shim_mmio_context *ctx, u64 offset, 
                             enum shim_mmio_reg_type type);

/* --- 统计和调试函数 --- */

/**
 * @brief 获取MMIO统计信息
 * 
 * 获取MMIO访问的统计信息。
 * 
 * @param ctx MMIO上下文指针
 * @param stats 输出统计信息
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_get_stats(struct shim_mmio_context *ctx, struct shim_mmio_stats *stats);

/**
 * @brief 重置MMIO统计信息
 * 
 * 重置MMIO访问的统计信息。
 * 
 * @param ctx MMIO上下文指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_reset_stats(struct shim_mmio_context *ctx);

/**
 * @brief 转储MMIO区域信息
 * 
 * 打印MMIO区域信息，用于调试。
 * 
 * @param ctx MMIO上下文指针
 */
void shim_mmio_dump_regions(struct shim_mmio_context *ctx);

/**
 * @brief 转储访问模式
 * 
 * 打印学习到的访问模式，用于调试。
 * 
 * @param ctx MMIO上下文指针
 */
void shim_mmio_dump_patterns(struct shim_mmio_context *ctx);

/* --- 自适应配置函数 --- */

/**
 * @brief 启用自适应学习
 * 
 * 启用或禁用自适应学习功能。
 * 
 * @param ctx MMIO上下文指针
 * @param enabled 是否启用
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_set_adaptive(struct shim_mmio_context *ctx, bool enabled);

/**
 * @brief 设置自适应参数
 * 
 * 设置自适应学习的参数。
 * 
 * @param ctx MMIO上下文指针
 * @param threshold 自适应阈值
 * @param confidence 模式置信度阈值
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_set_adaptive_params(struct shim_mmio_context *ctx, 
                                 u32 threshold, u32 confidence);

/**
 * @brief 应用自适应配置
 * 
 * 根据学习结果应用自适应配置。
 * 
 * @param ctx MMIO上下文指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_apply_adaptive_config(struct shim_mmio_context *ctx);

/* --- mdev接口适配函数 --- */

/**
 * @brief mdev读取接口适配函数
 *
 * 适配mdev读取接口到MMIO模块。
 *
 * @param mdev mdev设备指针
 * @param buf 用户缓冲区
 * @param count 读取字节数
 * @param ppos 读取位置
 * @return 成功返回读取字节数，失败返回负错误码
 */
ssize_t shim_mmio_read(struct mdev_device *mdev, char __user *buf,
                     size_t count, loff_t *ppos);

/**
 * @brief mdev写入接口适配函数
 *
 * 适配mdev写入接口到MMIO模块。
 *
 * @param mdev mdev设备指针
 * @param buf 用户缓冲区
 * @param count 写入字节数
 * @param ppos 写入位置
 * @return 成功返回写入字节数，失败返回负错误码
 */
ssize_t shim_mmio_write(struct mdev_device *mdev, const char __user *buf,
                      size_t count, loff_t *ppos);

/**
 * @brief mdev mmap接口适配函数
 *
 * 适配mdev内存映射接口到MMIO模块。
 *
 * @param mdev mdev设备指针
 * @param vma 虚拟内存区域指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mmio_mmap(struct mdev_device *mdev, struct vm_area_struct *vma);

#endif /* _SHIM_MMIO_H_ */