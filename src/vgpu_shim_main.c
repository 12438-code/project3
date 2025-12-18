/**
 * @file vgpu_shim_main.c
 * @brief vGPU-Shim-Mdev 主模块实现
 * 
 * 本文件实现了vGPU-Shim-Mdev项目的主模块，包括模块初始化、
 * 清理功能以及VFIO mdev驱动的注册。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/pci.h>
#include <linux/device.h>
#include <linux/mutex.h>
#include <linux/atomic.h>
#include <linux/slab.h>
#include <linux/errno.h>
#include <linux/string.h>
#include <linux/platform_device.h>
#include <linux/mdev.h>
#include "../include/shim_core.h"
#include "../include/shim_registry.h"
#include "../include/hal_interface.h"

/* 日志宏定义 */
#define MAIN_DEBUG(fmt, ...)   pr_debug("[MAIN] " fmt, ##__VA_ARGS__)
#define MAIN_INFO(fmt, ...)    pr_info("[MAIN] " fmt, ##__VA_ARGS__)
#define MAIN_WARN(fmt, ...)    pr_warn("[MAIN] " fmt, ##__VA_ARGS__)
#define MAIN_ERROR(fmt, ...)   pr_err("[MAIN] " fmt, ##__VA_ARGS__)

/* 模块参数定义 */
static u32 max_vgpu_count = 8;
module_param(max_vgpu_count, uint, 0444);
MODULE_PARM_DESC(max_vgpu_count, "Maximum number of vGPU instances (1-32)");

static bool debug_enabled = false;
module_param(debug_enabled, bool, 0644);
MODULE_PARM_DESC(debug_enabled, "Enable debug logging");

static u32 hal_mode = 0; /* 0=MOCK, 1=REAL */
module_param(hal_mode, uint, 0444);
MODULE_PARM_DESC(hal_mode, "HAL mode: 0=Mock, 1=Real");

#define VENDOR_ID 0x10DE /* NVIDIA */
#define DEVICE_ID 0x1234 /* Mock device */

static u16 vendor_id = VENDOR_ID;
module_param(vendor_id, ushort, 0444);
MODULE_PARM_DESC(vendor_id, "PCI Vendor ID to emulate");

static u16 device_id = DEVICE_ID;
module_param(device_id, ushort, 0444);
MODULE_PARM_DESC(device_id, "PCI Device ID to emulate");

/* 全局变量 */
static struct vgpu_shim_dev *g_shim_dev = NULL;
static struct shim_registry_state *g_registry_state = NULL;
static bool g_module_initialized = false;
static DEFINE_MUTEX(g_init_mutex);

/* 虚拟平台设备 */
static struct platform_device *vgpu_mock_pdev = NULL;

/* 暂时移除mdev父操作定义，避免编译错误 */

/* 模块信息 */
MODULE_AUTHOR("vGPU-Shim-Mdev Development Team");
MODULE_DESCRIPTION("vGPU Shim Mediated Device Driver");
MODULE_LICENSE("GPL v2");
MODULE_VERSION("1.0");

/* 设备ID表 */
static const struct pci_device_id vgpu_shim_pci_table[] = {
    { PCI_DEVICE(VENDOR_ID, DEVICE_ID) },
    { 0, }
};
MODULE_DEVICE_TABLE(pci, vgpu_shim_pci_table);

/* --- 前向声明 --- */
static int vgpu_shim_probe(struct pci_dev *pdev, const struct pci_device_id *id);
static void vgpu_shim_remove(struct pci_dev *pdev);
/* 前向声明，避免重复定义 */
extern int vgpu_shim_init_hal(void);
extern void vgpu_shim_cleanup_hal(void);
extern int vgpu_shim_init_subsystems(void);
extern void vgpu_shim_cleanup_subsystems(void);

/* 平台设备释放函数 */
static void vgpu_platform_device_release(struct device *dev)
{
    MAIN_INFO("Platform device released: %s\n", dev_name(dev));
    /* 平台设备资源清理由platform_device_unregister处理 */
}

/* --- PCI驱动结构 --- */
static struct pci_driver vgpu_shim_pci_driver = {
    .name = "vgpu_shim",
    .id_table = vgpu_shim_pci_table,
    .probe = vgpu_shim_probe,
    .remove = vgpu_shim_remove,
};

/* --- 模块初始化和清理函数 --- */

/**
 * @brief 模块初始化函数
 * 
 * 初始化vGPU-Shim-Mdev模块，包括HAL初始化、PCI驱动注册等。
 * 
 * @return 成功返回0，失败返回负错误码
 */
int __init vgpu_shim_init(void)
{
    int ret;
    
    MAIN_INFO("Initializing vGPU-Shim-Mdev module v%s\n", "1.0");
    MAIN_INFO("Module parameters: max_vgpu_count=%u, debug=%s, hal_mode=%u\n",
              max_vgpu_count, debug_enabled ? "enabled" : "disabled", hal_mode);
    
    mutex_lock(&g_init_mutex);
    
    /* 检查参数有效性 */
    if (max_vgpu_count == 0 || max_vgpu_count > 32) {
        MAIN_ERROR("Invalid max_vgpu_count: %u (must be 1-32)\n", max_vgpu_count);
        ret = -EINVAL;
        goto err_unlock;
    }
    
    if (hal_mode > 1) {
        MAIN_ERROR("Invalid hal_mode: %u (must be 0 or 1)\n", hal_mode);
        ret = -EINVAL;
        goto err_unlock;
    }
    
    /* 初始化HAL层 */
    ret = vgpu_shim_init_hal();
    if (ret) {
        MAIN_ERROR("Failed to initialize HAL: %d\n", ret);
        goto err_unlock;
    }
    
    /* 初始化子系统 */
    ret = vgpu_shim_init_subsystems();
    if (ret) {
        MAIN_ERROR("Failed to initialize subsystems: %d\n", ret);
        goto err_cleanup_hal;
    }
    
    /* 创建虚拟平台设备，避免与NVIDIA驱动冲突 */
    MAIN_INFO("Creating virtual platform device for mdev parent\n");
    vgpu_mock_pdev = platform_device_register_simple("vgpu_shim_parent", -1, NULL, 0);
    if (IS_ERR(vgpu_mock_pdev)) {
        ret = PTR_ERR(vgpu_mock_pdev);
        MAIN_ERROR("Failed to register platform device: %d\n", ret);
        goto err_cleanup_subsystems;
    }
    
    /* 设置平台设备数据，便于调试和管理 */
    platform_set_drvdata(vgpu_mock_pdev, "vgpu_shim_parent_device");
    
    /* 设置设备名称和描述 */
    dev_set_name(&vgpu_mock_pdev->dev, "vgpu_shim_parent");
    vgpu_mock_pdev->dev.release = vgpu_platform_device_release;
    
    MAIN_INFO("Virtual platform device created: %s\n", dev_name(&vgpu_mock_pdev->dev));
    
    /* 初始化Registry模块，使用虚拟平台设备 */
    g_registry_state = shim_registry_init(&vgpu_mock_pdev->dev, max_vgpu_count);
    if (!g_registry_state) {
        MAIN_ERROR("Failed to initialize registry\n");
        ret = -ENOMEM;
        goto err_unregister_platform;
    }
    
    /* 设置全局设备指针 */
    g_shim_dev = kzalloc(sizeof(*g_shim_dev), GFP_KERNEL);
    if (g_shim_dev) {
        g_shim_dev->dev = &vgpu_mock_pdev->dev;
        g_shim_dev->max_vgpu_count = max_vgpu_count;
    }
    
    /* 注册mdev父设备 - 使用Linux 6.8新API */
    MAIN_INFO("Registering mdev parent device\n");
    ret = register_mdev_mechanism(&vgpu_mock_pdev->dev);
    if (ret) {
        MAIN_ERROR("Failed to register mdev mechanism: %d\n", ret);
        goto err_cleanup_registry;
    }
    
    /* 仍然注册PCI驱动，但不期望它能绑定设备 */
    ret = pci_register_driver(&vgpu_shim_pci_driver);
    if (ret) {
        MAIN_ERROR("Failed to register PCI driver: %d\n", ret);
        goto err_cleanup_registry;
    }
    
    g_module_initialized = true;
    mutex_unlock(&g_init_mutex);
    
    MAIN_INFO("vGPU-Shim-Mdev module initialized successfully with virtual platform device\n");
    return 0;
    
err_cleanup_registry:
    if (g_registry_state) {
        shim_registry_cleanup(g_registry_state);
        g_registry_state = NULL;
    }
    
err_unregister_platform:
    if (vgpu_mock_pdev) {
        platform_device_unregister(vgpu_mock_pdev);
        vgpu_mock_pdev = NULL;
    }
    
err_cleanup_subsystems:
    vgpu_shim_cleanup_subsystems();
    
err_cleanup_hal:
    vgpu_shim_cleanup_hal();
    
err_unlock:
    mutex_unlock(&g_init_mutex);
    return ret;
}

/**
 * @brief 模块清理函数
 * 
 * 清理vGPU-Shim-Mdev模块，释放所有资源。
 */
void __exit vgpu_shim_exit(void)
{
    MAIN_INFO("Cleaning up vGPU-Shim-Mdev module\n");
    
    mutex_lock(&g_init_mutex);
    
    if (!g_module_initialized) {
        mutex_unlock(&g_init_mutex);
        return;
    }
    
    /* 注销PCI驱动 */
    pci_unregister_driver(&vgpu_shim_pci_driver);
    
    /* 注销虚拟平台设备 */
    if (vgpu_mock_pdev) {
        MAIN_INFO("Unregistering virtual platform device: %s\n", dev_name(&vgpu_mock_pdev->dev));
        platform_device_unregister(vgpu_mock_pdev);
        vgpu_mock_pdev = NULL;
    }
    
    /* 清理Registry */
    if (g_registry_state) {
        shim_registry_cleanup(g_registry_state);
        g_registry_state = NULL;
    }
    
    /* 清理子系统 */
    vgpu_shim_cleanup_subsystems();
    
    /* 清理HAL层 */
    vgpu_shim_cleanup_hal();
    
    g_module_initialized = false;
    mutex_unlock(&g_init_mutex);
    
    MAIN_INFO("vGPU-Shim-Mdev module cleaned up successfully\n");
}

/* --- PCI驱动函数 --- */

/**
 * @brief PCI设备探测函数
 * 
 * 当匹配的PCI设备被发现时调用此函数。
 * 
 * @param pdev PCI设备指针
 * @param id 设备ID表项
 * @return 成功返回0，失败返回负错误码
 */
static int vgpu_shim_probe(struct pci_dev *pdev, const struct pci_device_id *id)
{
    struct vgpu_shim_dev *shim_dev;
    int ret;
    
    MAIN_INFO("Probing PCI device: %04x:%04x\n", pdev->vendor, pdev->device);
    
    /* 分配主设备结构 */
    shim_dev = kzalloc(sizeof(*shim_dev), GFP_KERNEL);
    if (!shim_dev) {
        MAIN_ERROR("Failed to allocate shim device\n");
        return -ENOMEM;
    }
    
    /* 初始化主设备结构 */
    shim_dev->pdev = pdev;
    shim_dev->dev = &pdev->dev;
    shim_dev->max_vgpu_count = max_vgpu_count;
    mutex_init(&shim_dev->vgpu_lock);
    INIT_LIST_HEAD(&shim_dev->vgpu_list);
    atomic_set(&shim_dev->vgpu_count, 0);
    
    /* 设置HAL模式 */
    shim_dev->hal_mode = hal_mode == 0 ? HAL_MODE_MOCK : HAL_MODE_REAL;
    
    /* 启用PCI设备 */
    ret = pci_enable_device(pdev);
    if (ret) {
        MAIN_ERROR("Failed to enable PCI device: %d\n", ret);
        goto err_free_shim_dev;
    }
    
    /* 请求PCI区域 */
    ret = pci_request_regions(pdev, "vgpu_shim");
    if (ret) {
        MAIN_ERROR("Failed to request PCI regions: %d\n", ret);
        goto err_disable_device;
    }
    
    /* 设置PCI DMA */
    pci_set_master(pdev);
    ret = dma_set_mask(&pdev->dev, DMA_BIT_MASK(64));
    if (ret) {
        MAIN_WARN("Failed to set 64-bit DMA mask, trying 32-bit\n");
        ret = dma_set_mask(&pdev->dev, DMA_BIT_MASK(32));
        if (ret) {
            MAIN_ERROR("Failed to set DMA mask: %d\n", ret);
            goto err_release_regions;
        }
    }
    
    /* 设置PCI私有数据 */
    pci_set_drvdata(pdev, shim_dev);
    
    /* 初始化Registry */
    g_registry_state = shim_registry_init(&pdev->dev, max_vgpu_count);
    if (!g_registry_state) {
        MAIN_ERROR("Failed to initialize registry\n");
        ret = -ENOMEM;
        goto err_clear_drvdata;
    }
    
    /* 设置全局设备指针 */
    g_shim_dev = shim_dev;
    
    MAIN_INFO("PCI device probed successfully\n");
    return 0;
    
err_clear_drvdata:
    pci_set_drvdata(pdev, NULL);
    
err_release_regions:
    pci_release_regions(pdev);
    
err_disable_device:
    pci_disable_device(pdev);
    
err_free_shim_dev:
    kfree(shim_dev);
    return ret;
}

/**
 * @brief PCI设备移除函数
 * 
 * 当PCI设备被移除时调用此函数。
 * 
 * @param pdev PCI设备指针
 */
static void vgpu_shim_remove(struct pci_dev *pdev)
{
    struct vgpu_shim_dev *shim_dev = pci_get_drvdata(pdev);
    
    MAIN_INFO("Removing PCI device: %04x:%04x\n", pdev->vendor, pdev->device);
    
    if (!shim_dev)
        return;
    
    /* 清理Registry */
    if (g_registry_state) {
        shim_registry_cleanup(g_registry_state);
        g_registry_state = NULL;
    }
    
    /* 清理PCI资源 */
    pci_set_drvdata(pdev, NULL);
    pci_release_regions(pdev);
    pci_disable_device(pdev);
    
    /* 释放主设备结构 */
    kfree(shim_dev);
    g_shim_dev = NULL;
    
    MAIN_INFO("PCI device removed successfully\n");
}

/* --- HAL初始化和清理函数 --- */
/* 这些函数在shim_core.c中定义，这里只声明 */

/* --- 模块导出函数 --- */

/**
 * @brief 获取主设备指针
 * 
 * 获取全局主设备指针。
 * 
 * @return 主设备指针
 */
struct vgpu_shim_dev *vgpu_shim_get_device(void)
{
    return g_shim_dev;
}

/**
 * @brief 获取Registry状态
 * 
 * 获取全局Registry状态指针。
 * 
 * @return Registry状态指针
 */
struct shim_registry_state *vgpu_shim_get_registry(void)
{
    return g_registry_state;
}

/**
 * @brief 检查模块是否已初始化
 * 
 * 检查模块是否已完成初始化。
 * 
 * @return 已初始化返回true，否则返回false
 */
bool vgpu_shim_is_initialized(void)
{
    return g_module_initialized;
}

/**
 * @brief 获取模块参数
 * 
 * 获取当前模块参数配置。
 * 
 * @param max_vgpu 输出最大vGPU数量
 * @param debug 输出调试标志
 * @param mode 输出HAL模式
 */
void vgpu_shim_get_params(u32 *max_vgpu, bool *debug, enum hal_mode *mode)
{
    if (max_vgpu)
        *max_vgpu = max_vgpu_count;
    if (debug)
        *debug = debug_enabled;
    if (mode)
        *mode = hal_mode == 0 ? HAL_MODE_MOCK : HAL_MODE_REAL;
}

/* --- 模块注册 --- */
module_init(vgpu_shim_init);
module_exit(vgpu_shim_exit);

/* --- 导出符号 --- */
EXPORT_SYMBOL(vgpu_shim_get_device);
EXPORT_SYMBOL(vgpu_shim_get_registry);
EXPORT_SYMBOL(vgpu_shim_is_initialized);
EXPORT_SYMBOL(vgpu_shim_get_params);