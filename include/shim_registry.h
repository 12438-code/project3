/**
 * @file shim_registry.h
 * @brief vGPU-Shim-Mdev Registry模块接口定义
 * 
 * 本文件定义了vGPU-Shim-Mdev项目的Registry模块接口，
 * 包括mdev设备注册、sysfs节点管理和设备枚举功能。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#ifndef _SHIM_REGISTRY_H_
#define _SHIM_REGISTRY_H_

#include <linux/mdev.h>
#include <linux/device.h>
#include <linux/kobject.h>
#include <linux/sysfs.h>
#include "shim_core.h"

/* Registry相关常量定义 */
#define VGPU_SHIM_MAX_MDEV_TYPES    4       /**< 最大mdev设备类型数 */
#define VGPU_SHIM_MDEV_NAME_PREFIX  "vgpu"  /**< vGPU设备名称前缀 */
#define VGPU_SHIM_SYSFS_NAME        "vgpu_shim" /**< sysfs目录名 */

/* mdev设备类型结构体 */
struct vgpu_mdev_type {
    const char *name;                /**< 类型名称 */
    const char *description;         /**< 类型描述 */
    u32 max_instances;               /**< 最大实例数 */
    u32 available_instances;         /**< 可用实例数 */
    struct attribute_group *attr_groups[3]; /**< 属性组数组 */
};

/* Registry状态结构体 */
struct shim_registry_state {
    struct device *dev;              /**< 关联的设备 */
    struct mdev_parent_ops *parent_ops; /**< mdev父操作 */
    struct class *vgpu_class;        /**< vGPU设备类 */
    struct kobject *vgpu_kobj;       /**< vGPU sysfs kobject */
    
    /* mdev类型管理 */
    struct vgpu_mdev_type mdev_types[VGPU_SHIM_MAX_MDEV_TYPES]; /**< mdev类型数组 */
    u32 active_mdev_types;           /**< 激活的mdev类型数 */
    
    /* 设备管理 */
    struct list_head vgpu_list;      /**< vGPU设备列表 */
    struct mutex vgpu_lock;           /**< vGPU列表锁 */
    atomic_t vgpu_count;             /**< 当前vGPU数量 */
    u32 max_vgpu_count;              /**< 最大vGPU数量 */
    
    /* 统计信息 */
    atomic_t total_created;          /**< 总创建数 */
    atomic_t total_removed;           /**< 总删除数 */
    atomic_t create_failures;         /**< 创建失败数 */
    
    /* 调试信息 */
    bool debug_enabled;               /**< 是否启用调试 */
    u32 debug_level;                  /**< 调试级别 */
};

/* sysfs属性结构体 */
struct vgpu_sysfs_attr {
    struct attribute attr;            /**< 属性结构 */
    ssize_t (*show)(struct shim_vgpu_dev *vgpu, char *buf); /**< 显示函数 */
    ssize_t (*store)(struct shim_vgpu_dev *vgpu, const char *buf, size_t count); /**< 存储函数 */
};

/* --- Registry初始化和清理函数 --- */

/**
 * @brief 初始化Registry模块
 * 
 * 初始化vGPU Registry模块，设置mdev父操作和sysfs节点。
 * 
 * @param dev 关联的设备指针
 * @param max_vgpu_count 最大vGPU数量
 * @return 成功返回Registry状态指针，失败返回NULL
 */
struct shim_registry_state *shim_registry_init(struct device *dev, u32 max_vgpu_count);

/**
 * @brief 清理Registry模块
 * 
 * 清理vGPU Registry模块，释放所有资源。
 * 
 * @param state Registry状态指针
 */
void shim_registry_cleanup(struct shim_registry_state *state);

/**
 * @brief 获取Registry状态
 * 
 * 获取当前Registry的状态信息。
 * 
 * @return Registry状态指针
 */
struct shim_registry_state *shim_registry_get_state(void);

/* --- mdev设备管理函数 --- */

/**
 * @brief 注册mdev设备
 * 
 * 向VFIO-Mdev框架注册mdev设备。
 * 
 * @param dev 物理设备指针
 * @return 成功返回0，失败返回负错误码
 */
int vgpu_register_device(struct device *dev);

/**
 * @brief 注销mdev设备
 * 
 * 从VFIO-Mdev框架注销mdev设备。
 * 
 * @param dev 物理设备指针
 * @return 成功返回0，失败返回负错误码
 */
int vgpu_unregister_device(struct device *dev);

/**
 * @brief 创建mdev设备类型
 * 
 * 创建新的mdev设备类型。
 * 
 * @param name 类型名称
 * @param description 类型描述
 * @param max_instances 最大实例数
 * @return 成功返回0，失败返回负错误码
 */
int register_mdev_type(const char *name, const char *description, u32 max_instances);

/**
 * @brief 销毁mdev设备类型
 * 
 * 销毁指定的mdev设备类型。
 * 
 * @param name 类型名称
 * @return 成功返回0，失败返回负错误码
 */
int unregister_mdev_type(const char *name);

/**
 * @brief 查找mdev类型
 * 
 * 根据名称查找mdev设备类型。
 * 
 * @param name 类型名称
 * @return 成功返回mdev类型指针，失败返回NULL
 */
struct vgpu_mdev_type *find_mdev_type(const char *name);

/* --- sysfs管理函数 --- */

/**
 * @brief 初始化sysfs属性
 * 
 * 初始化vGPU设备的sysfs属性。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int vgpu_sysfs_init(struct shim_vgpu_dev *vgpu);

/**
 * @brief 清理sysfs属性
 * 
 * 清理vGPU设备的sysfs属性。
 * 
 * @param vgpu vGPU设备指针
 */
void vgpu_sysfs_cleanup(struct shim_vgpu_dev *vgpu);

/**
 * @brief 创建sysfs文件
 * 
 * 为vGPU设备创建sysfs属性文件。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int create_vgpu_sysfs_files(struct shim_vgpu_dev *vgpu);

/**
 * @brief 删除sysfs文件
 * 
 * 删除vGPU设备的sysfs属性文件。
 * 
 * @param vgpu vGPU设备指针
 */
void remove_vgpu_sysfs_files(struct shim_vgpu_dev *vgpu);

/**
 * @brief sysfs属性显示函数
 * 
 * 通用的sysfs属性显示函数。
 * 
 * @param kobj kobject指针
 * @param attr 属性指针
 * @param buf 输出缓冲区
 * @return 成功返回字节数，失败返回负错误码
 */
ssize_t vgpu_attr_show(struct kobject *kobj, struct attribute *attr, char *buf);

/**
 * @brief sysfs属性存储函数
 * 
 * 通用的sysfs属性存储函数。
 * 
 * @param kobj kobject指针
 * @param attr 属性指针
 * @param buf 输入缓冲区
 * @param count 输入字节数
 * @return 成功返回字节数，失败返回负错误码
 */
ssize_t vgpu_attr_store(struct kobject *kobj, struct attribute *attr, 
                       const char *buf, size_t count);

/* --- 设备枚举和管理函数 --- */

/**
 * @brief 枚举vGPU设备
 * 
 * 枚举当前所有的vGPU设备。
 * 
 * @param state Registry状态指针
 * @param buf 输出缓冲区
 * @param count 缓冲区大小
 * @return 成功返回写入的字节数，失败返回负错误码
 */
ssize_t enumerate_vgpu_devices(struct shim_registry_state *state, char *buf, size_t count);

/**
 * @brief 添加vGPU设备到列表
 * 
 * 将vGPU设备添加到Registry的设备列表中。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int add_vgpu_to_registry(struct shim_vgpu_dev *vgpu);

/**
 * @brief 从Registry中移除vGPU设备
 * 
 * 将vGPU设备从Registry的设备列表中移除。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int remove_vgpu_from_registry(struct shim_vgpu_dev *vgpu);

/**
 * @brief 根据名称查找vGPU设备
 * 
 * 根据设备名称查找vGPU设备。
 * 
 * @param name 设备名称
 * @return 成功返回vGPU设备指针，失败返回NULL
 */
struct shim_vgpu_dev *find_vgpu_by_name(const char *name);

/**
 * @brief 根据实例ID查找vGPU设备
 * 
 * 根据实例ID查找vGPU设备。
 * 
 * @param instance_id 实例ID
 * @return 成功返回vGPU设备指针，失败返回NULL
 */
struct shim_vgpu_dev *find_vgpu_by_instance_id(u32 instance_id);

/* --- 统计和调试函数 --- */

/**
 * @brief 获取Registry统计信息
 * 
 * 获取Registry模块的统计信息。
 * 
 * @param state Registry状态指针
 * @param buf 输出缓冲区
 * @param count 缓冲区大小
 * @return 成功返回写入的字节数，失败返回负错误码
 */
ssize_t get_registry_stats(struct shim_registry_state *state, char *buf, size_t count);

/**
 * @brief 重置Registry统计信息
 * 
 * 重置Registry模块的统计信息。
 * 
 * @param state Registry状态指针
 * @return 成功返回0，失败返回负错误码
 */
int reset_registry_stats(struct shim_registry_state *state);

/**
 * @brief 启用Registry调试
 * 
 * 启用或禁用Registry模块的调试功能。
 * 
 * @param state Registry状态指针
 * @param enabled 是否启用调试
 * @param level 调试级别
 * @return 成功返回0，失败返回负错误码
 */
int set_registry_debug(struct shim_registry_state *state, bool enabled, u32 level);

/**
 * @brief 转储Registry状态
 * 
 * 打印Registry模块的当前状态，用于调试。
 * 
 * @param state Registry状态指针
 */
void dump_registry_state(struct shim_registry_state *state);

/* --- mdev父操作函数 --- */

/**
 * @brief mdev创建回调
 * 
 * mdev设备创建时的回调函数。
 * 
 * @param kobj kobject指针
 * @param mdev mdev设备指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mdev_create(struct mdev_device *mdev);

/**
 * @brief mdev删除回调
 * 
 * mdev设备删除时的回调函数。
 * 
 * @param mdev mdev设备指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mdev_remove(struct mdev_device *mdev);

/**
 * @brief mdev打开回调
 * 
 * mdev设备打开时的回调函数。
 * 
 * @param mdev mdev设备指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mdev_open(struct mdev_device *mdev);

/**
 * @brief mdev关闭回调
 * 
 * mdev设备关闭时的回调函数。
 * 
 * @param mdev mdev设备指针
 */
void shim_mdev_release(struct mdev_device *mdev);

/**
 * @brief mdev读取回调
 * 
 * mdev设备读取时的回调函数。
 * 
 * @param mdev mdev设备指针
 * @param buf 用户缓冲区
 * @param count 读取字节数
 * @param ppos 读取位置
 * @return 成功返回读取字节数，失败返回负错误码
 */
ssize_t shim_mdev_read(struct mdev_device *mdev, char __user *buf, 
                       size_t count, loff_t *ppos);

/**
 * @brief mdev写入回调
 * 
 * mdev设备写入时的回调函数。
 * 
 * @param mdev mdev设备指针
 * @param buf 用户缓冲区
 * @param count 写入字节数
 * @param ppos 写入位置
 * @return 成功返回写入字节数，失败返回负错误码
 */
ssize_t shim_mdev_write(struct mdev_device *mdev, const char __user *buf, 
                        size_t count, loff_t *ppos);

/**
 * @brief mdev mmap回调
 * 
 * mdev设备内存映射时的回调函数。
 * 
 * @param mdev mdev设备指针
 * @param vma 虚拟内存区域指针
 * @return 成功返回0，失败返回负错误码
 */
int shim_mdev_mmap(struct mdev_device *mdev, struct vm_area_struct *vma);

/**
 * @brief mdev ioctl回调
 * 
 * mdev设备ioctl操作时的回调函数。
 * 
 * @param mdev mdev设备指针
 * @param cmd ioctl命令
 * @param arg ioctl参数
 * @return 成功返回0，失败返回负错误码
 */
long shim_mdev_ioctl(struct mdev_device *mdev, unsigned int cmd, unsigned long arg);

/* --- Linux 6.8 mdev注册机制 --- */

/**
 * @brief 注册mdev机制
 *
 * 为Linux 6.8内核注册mdev父设备。
 *
 * @param dev 父设备指针
 * @return 成功返回0，失败返回负错误码
 */
int register_mdev_mechanism(struct device *dev);

/**
 * @brief 注销mdev机制
 *
 * 注销Linux 6.8内核的mdev父设备。
 *
 * @param dev 父设备指针
 */
void unregister_mdev_mechanism(struct device *dev);

#endif /* _SHIM_REGISTRY_H_ */