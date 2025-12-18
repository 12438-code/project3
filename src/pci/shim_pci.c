/**
 * @file shim_pci.c
 * @brief vGPU-Shim-Mdev PCI配置空间模拟实现
 * 
 * 本文件实现了vGPU-Shim-Mdev项目的PCI配置空间模拟功能，
 * 包括PCI配置空间的初始化、读写操作、BAR管理等。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/string.h>
#include <linux/slab.h>
#include <linux/pci.h>
#include <linux/mutex.h>
#include <linux/printk.h>
#include <linux/byteorder/generic.h>
#include "../../include/shim_core.h"
#include "shim_pci.h"

/* 日志宏定义 */
#define PCI_DEBUG_ENABLED() (0)  /* 默认关闭调试 */
#define PCI_DEBUG(fmt, ...)   pr_debug("[PCI] " fmt, ##__VA_ARGS__)
#define PCI_INFO(fmt, ...)    pr_info("[PCI] " fmt, ##__VA_ARGS__)
#define PCI_WARN(fmt, ...)    pr_warn("[PCI] " fmt, ##__VA_ARGS__)
#define PCI_ERROR(fmt, ...)   pr_err("[PCI] " fmt, ##__VA_ARGS__)

/* PCI能力ID定义 */
#define PCI_CAP_ID_PM          0x01  /* 电源管理 */
#define PCI_CAP_ID_AGP         0x02  /* AGP */
#define PCI_CAP_ID_VPD         0x03  /* VPD */
#define PCI_CAP_ID_MSI         0x05  /* MSI */
#define PCI_CAP_ID_PCIX        0x07  /* PCI-X */
#define PCI_CAP_ID_HT          0x08  /* HyperTransport */
#define PCI_CAP_ID_VNDR        0x09  /* Vendor Specific */
#define PCI_CAP_ID_DBG         0x0A  /* Debug port */
#define PCI_CAP_ID_CCRC        0x0B  /* CompactPCI Central Resource Control */
#define PCI_CAP_ID_SHPC        0x0C  /* PCI Standard Hot-Plug Controller */
#define PCI_CAP_ID_SSVID       0x0D  /* Bridge subsystem vendor/device ID */
#define PCI_CAP_ID_AGP3        0x0E  /* AGP Target PCI-PCI bridge */
#define PCI_CAP_ID_SECDEV      0x0F  /* Secure Device */
#define PCI_CAP_ID_EXP         0x10  /* PCI Express */
#define PCI_CAP_ID_MSIX        0x11  /* MSI-X */
#define PCI_CAP_ID_SATA        0x12  /* SATA Data/Index Conf. */
#define PCI_CAP_ID_AF          0x13  /* PCI Advanced Features */

/* 辅助函数声明 */
static u32 pci_size_to_mask(u32 size);
static int pci_bar_is_64bit(u32 bar_value);
static void pci_write_config_value(struct shim_vgpu_dev *vgpu, u32 offset, u32 value, u32 size);
static u32 pci_read_config_value(struct shim_vgpu_dev *vgpu, u32 offset, u32 size);
static int pci_validate_bar_access(struct shim_vgpu_dev *vgpu, int bar_num);
static void pci_update_command_reg(struct shim_vgpu_dev *vgpu, u16 new_value);
static void pci_update_bar_reg(struct shim_vgpu_dev *vgpu, int bar_num, u32 value);

/* --- PCI配置空间管理函数 --- */

int init_pci_config_space(struct shim_vgpu_dev *vgpu)
{
    struct pci_config_space *config;
    struct pci_device_info dev_info;
    int ret;
    
    if (!vgpu) {
        PCI_ERROR("init_pci_config_space: invalid vgpu device\n");
        return -EINVAL;
    }
    
    /* 分配配置空间结构 */
    config = kzalloc(sizeof(*config), GFP_KERNEL);
    if (!config) {
        PCI_ERROR("init_pci_config_space: failed to allocate config space\n");
        return -ENOMEM;
    }
    
    mutex_init(&config->lock);
    config->initialized = false;
    
    /* 设置默认设备信息 */
    dev_info.vendor_id = MOCK_PCI_VENDOR_ID;
    dev_info.device_id = MOCK_PCI_DEVICE_ID;
    dev_info.subsystem_vendor_id = MOCK_PCI_SUBSYSTEM_VENDOR_ID;
    dev_info.subsystem_id = MOCK_PCI_SUBSYSTEM_ID;
    dev_info.revision_id = 0x01;
    dev_info.class_code[0] = 0x00;  /* 编程接口 */
    dev_info.class_code[1] = 0x00;  /* 子类 */
    dev_info.class_code[2] = 0x03;  /* 基类 - VGA控制器 */
    dev_info.header_type = 0x00;    /* 标准设备头 */
    dev_info.interrupt_pin = 0x01;  /* INTA */
    dev_info.interrupt_line = 0x00;
    
    /* 设置设备信息到配置空间 */
    ret = set_pci_device_info(vgpu, &dev_info);
    if (ret) {
        PCI_ERROR("init_pci_config_space: failed to set device info\n");
        kfree(config);
        return ret;
    }
    
    /* 初始化BAR配置 */
    ret = init_pci_bars(vgpu);
    if (ret) {
        PCI_ERROR("init_pci_config_space: failed to initialize bars\n");
        kfree(config);
        return ret;
    }
    
    /* 初始化PCI能力结构 */
    ret = init_pci_capabilities(vgpu);
    if (ret) {
        PCI_ERROR("init_pci_config_space: failed to initialize capabilities\n");
        kfree(config);
        return ret;
    }
    
    /* 设置配置空间指针 */
    mutex_lock(&vgpu->lock);
    memcpy(vgpu->pci_config, config->config, sizeof(vgpu->pci_config));
    mutex_unlock(&vgpu->lock);
    
    config->initialized = true;
    
    PCI_INFO("init_pci_config_space: PCI config space initialized for vGPU %s\n", vgpu->name);
    
    /* 调试信息 */
    if (PCI_DEBUG_ENABLED())
        dump_pci_config_space(vgpu);
    
    kfree(config);
    return 0;
}

void cleanup_pci_config_space(struct shim_vgpu_dev *vgpu)
{
    int i;
    
    if (!vgpu) {
        PCI_ERROR("cleanup_pci_config_space: invalid vgpu device\n");
        return;
    }
    
    PCI_INFO("cleanup_pci_config_space: cleaning up PCI config space for vGPU %s\n", vgpu->name);
    
    /* 清理BAR映射 */
    for (i = 0; i < PCI_BAR_COUNT; i++) {
        unmap_pci_bar(vgpu, i);
    }
    
    mutex_lock(&vgpu->lock);
    memset(vgpu->pci_config, 0, sizeof(vgpu->pci_config));
    mutex_unlock(&vgpu->lock);
}

int reset_pci_config_space(struct shim_vgpu_dev *vgpu)
{
    int ret;
    
    if (!vgpu) {
        PCI_ERROR("reset_pci_config_space: invalid vgpu device\n");
        return -EINVAL;
    }
    
    PCI_INFO("reset_pci_config_space: resetting PCI config space for vGPU %s\n", vgpu->name);
    
    /* 重新初始化配置空间 */
    ret = init_pci_config_space(vgpu);
    if (ret) {
        PCI_ERROR("reset_pci_config_space: failed to reinitialize config space\n");
        return ret;
    }
    
    return 0;
}

int pci_config_read(struct shim_vgpu_dev *vgpu, u32 offset, void *data, u32 size)
{
    u32 value;
    u8 *buf = (u8 *)data;
    
    if (!vgpu || !data) {
        PCI_ERROR("pci_config_read: invalid parameters\n");
        return -EINVAL;
    }
    
    if (offset + size > PCI_CONFIG_SPACE_SIZE) {
        PCI_ERROR("pci_config_read: invalid offset %u, size %u\n", offset, size);
        return -EINVAL;
    }
    
    if (size != 1 && size != 2 && size != 4) {
        PCI_ERROR("pci_config_read: invalid size %u\n", size);
        return -EINVAL;
    }
    
    mutex_lock(&vgpu->lock);
    
    /* pci_config 是数组成员，不需要NULL检查 */
    
    /* 读取配置值 */
    value = pci_read_config_value(vgpu, offset, size);
    
    /* 复制到用户缓冲区 */
    memcpy(buf, &value, size);
    
    mutex_unlock(&vgpu->lock);
    
    PCI_DEBUG("pci_config_read: vGPU %s, offset 0x%02x, size %u, value 0x%x\n",
              vgpu->name, offset, size, value);
    
    return 0;
}

int pci_config_write(struct shim_vgpu_dev *vgpu, u32 offset, const void *data, u32 size)
{
    u32 value;
    const u8 *buf = (const u8 *)data;
    int ret = 0;
    
    if (!vgpu || !data) {
        PCI_ERROR("pci_config_write: invalid parameters\n");
        return -EINVAL;
    }
    
    if (offset + size > PCI_CONFIG_SPACE_SIZE) {
        PCI_ERROR("pci_config_write: invalid offset %u, size %u\n", offset, size);
        return -EINVAL;
    }
    
    if (size != 1 && size != 2 && size != 4) {
        PCI_ERROR("pci_config_write: invalid size %u\n", size);
        return -EINVAL;
    }
    
    /* 从用户缓冲区复制值 */
    memcpy(&value, buf, size);
    
    mutex_lock(&vgpu->lock);
    
    /* pci_config 是数组成员，不需要NULL检查 */
    
    PCI_DEBUG("pci_config_write: vGPU %s, offset 0x%02x, size %u, value 0x%x\n",
              vgpu->name, offset, size, value);
    
    /* 特殊处理某些寄存器 */
    switch (offset) {
    case PCI_COMMAND_OFFSET:
        if (size == 2) {
            pci_update_command_reg(vgpu, (u16)value);
        } else {
            ret = -EINVAL;
        }
        break;
        
    case PCI_BAR0_OFFSET:
    case PCI_BAR1_OFFSET:
    case PCI_BAR2_OFFSET:
    case PCI_BAR3_OFFSET:
    case PCI_BAR4_OFFSET:
    case PCI_BAR5_OFFSET:
        if (size == 4) {
            int bar_num = (offset - PCI_BAR0_OFFSET) / 4;
            pci_update_bar_reg(vgpu, bar_num, value);
        } else {
            ret = -EINVAL;
        }
        break;
        
    default:
        /* 普通寄存器写入 */
        pci_write_config_value(vgpu, offset, value, size);
        break;
    }
    
    mutex_unlock(&vgpu->lock);
    
    return ret;
}

/* --- PCI BAR管理函数 --- */

int init_pci_bars(struct shim_vgpu_dev *vgpu)
{
    u64 bar_sizes[] = {
        MOCK_BAR0_SIZE,
        MOCK_BAR1_SIZE,
        MOCK_BAR2_SIZE,
        MOCK_BAR3_SIZE,
        MOCK_BAR4_SIZE,
        MOCK_BAR5_SIZE
    };
    int i;
    
    if (!vgpu) {
        PCI_ERROR("init_pci_bars: invalid vgpu device\n");
        return -EINVAL;
    }
    
    PCI_INFO("init_pci_bars: initializing PCI BARs for vGPU %s\n", vgpu->name);
    
    for (i = 0; i < PCI_BAR_COUNT; i++) {
        struct vgpu_bar_info *bar = &vgpu->bars[i];
        
        bar->size = bar_sizes[i];
        bar->flags = 0;
        bar->mapped_addr = NULL;
        bar->guest_phys_addr = 0;
        bar->active = false;
        
        /* 设置BAR标志 */
        if (bar_sizes[i] > 0) {
            if (i % 2 == 0 && i + 1 < PCI_BAR_COUNT && bar_sizes[i + 1] == 0) {
                /* 32位BAR */
                bar->flags = PCI_BAR_TYPE_32BIT_MEM;
            } else if (i % 2 == 0 && i + 1 < PCI_BAR_COUNT && bar_sizes[i + 1] > 0) {
                /* 64位BAR的低32位 */
                bar->flags = PCI_BAR_TYPE_64BIT_MEM;
            } else if (i % 2 == 1 && bar_sizes[i] == 0) {
                /* 64位BAR的高32位 */
                continue;
            }
        }
        
        /* 在配置空间中设置BAR大小和类型 */
        if (bar_sizes[i] > 0) {
            u32 bar_value = pci_size_to_mask(bar_sizes[i]) | bar->flags;
            pci_write_config_value(vgpu, PCI_BAR0_OFFSET + i * 4, bar_value, 4);
        }
        
        PCI_DEBUG("init_pci_bars: BAR%d - size=0x%llx, flags=0x%x\n",
                  i, bar->size, bar->flags);
    }
    
    return 0;
}

int map_pci_bar(struct shim_vgpu_dev *vgpu, int bar_num)
{
    struct vgpu_bar_info *bar;
    
    if (!vgpu || bar_num < 0 || bar_num >= PCI_BAR_COUNT) {
        PCI_ERROR("map_pci_bar: invalid parameters\n");
        return -EINVAL;
    }
    
    bar = &vgpu->bars[bar_num];
    
    if (bar->size == 0) {
        PCI_WARN("map_pci_bar: BAR%d has zero size, skipping\n", bar_num);
        return 0;
    }
    
    if (bar->active) {
        PCI_WARN("map_pci_bar: BAR%d already active\n", bar_num);
        return 0;
    }
    
    /* 检查BAR地址是否有效 */
    if (bar->guest_phys_addr == 0) {
        PCI_ERROR("map_pci_bar: BAR%d guest address not set\n", bar_num);
        return -EINVAL;
    }
    
    /* 这里应该调用HAL接口进行实际的映射 */
    /* 在Mock实现中，我们只是标记为激活 */
    bar->active = true;
    
    /* 更新活跃BAR位掩码 */
    vgpu->active_bars |= (1 << bar_num);
    
    PCI_INFO("map_pci_bar: mapped BAR%d to GPA 0x%llx (size 0x%llx)\n",
             bar_num, bar->guest_phys_addr, bar->size);
    
    return 0;
}

void unmap_pci_bar(struct shim_vgpu_dev *vgpu, int bar_num)
{
    struct vgpu_bar_info *bar;
    
    if (!vgpu || bar_num < 0 || bar_num >= PCI_BAR_COUNT) {
        PCI_ERROR("unmap_pci_bar: invalid parameters\n");
        return;
    }
    
    bar = &vgpu->bars[bar_num];
    
    if (!bar->active) {
        PCI_DEBUG("unmap_pci_bar: BAR%d not active\n", bar_num);
        return;
    }
    
    /* 这里应该调用HAL接口进行实际的取消映射 */
    /* 在Mock实现中，我们只是标记为非激活 */
    bar->active = false;
    
    /* 更新活跃BAR位掩码 */
    vgpu->active_bars &= ~(1 << bar_num);
    
    PCI_INFO("unmap_pci_bar: unmapped BAR%d\n", bar_num);
}

struct vgpu_bar_info *get_pci_bar_info(struct shim_vgpu_dev *vgpu, int bar_num)
{
    if (!vgpu || bar_num < 0 || bar_num >= PCI_BAR_COUNT) {
        PCI_ERROR("get_pci_bar_info: invalid parameters\n");
        return NULL;
    }
    
    return &vgpu->bars[bar_num];
}

int update_pci_bar_address(struct shim_vgpu_dev *vgpu, int bar_num, u64 address)
{
    struct vgpu_bar_info *bar;
    
    if (!vgpu || bar_num < 0 || bar_num >= PCI_BAR_COUNT) {
        PCI_ERROR("update_pci_bar_address: invalid parameters\n");
        return -EINVAL;
    }
    
    bar = &vgpu->bars[bar_num];
    
    if (bar->size == 0) {
        PCI_WARN("update_pci_bar_address: BAR%d has zero size\n", bar_num);
        return 0;
    }
    
    /* 地址对齐检查 */
    if (address & (PAGE_SIZE - 1)) {
        PCI_WARN("update_pci_bar_address: BAR%d address 0x%llx not page aligned\n",
                 bar_num, address);
    }
    
    bar->guest_phys_addr = address;
    
    /* 更新配置空间中的BAR值 */
    if (bar_num < 6) {
        u32 bar_value = (u32)(address & 0xFFFFFFFF) | bar->flags;
        pci_write_config_value(vgpu, PCI_BAR0_OFFSET + bar_num * 4, bar_value, 4);
        
        /* 如果是64位BAR，还需要设置高32位 */
        if (bar->flags == PCI_BAR_TYPE_64BIT_MEM && bar_num + 1 < PCI_BAR_COUNT) {
            u32 bar_high = (u32)(address >> 32);
            pci_write_config_value(vgpu, PCI_BAR0_OFFSET + (bar_num + 1) * 4, bar_high, 4);
        }
    }
    
    PCI_INFO("update_pci_bar_address: BAR%d address updated to 0x%llx\n", bar_num, address);
    
    return 0;
}

/* --- PCI能力管理函数 --- */

int init_pci_capabilities(struct shim_vgpu_dev *vgpu)
{
    int ret;
    
    if (!vgpu) {
        PCI_ERROR("init_pci_capabilities: invalid vgpu device\n");
        return -EINVAL;
    }
    
    PCI_INFO("init_pci_capabilities: initializing PCI capabilities for vGPU %s\n", vgpu->name);
    
    /* 设置能力指针 */
    pci_write_config_value(vgpu, PCI_CAPABILITY_PTR_OFFSET, 0x40, 1);
    
    /* 添加电源管理能力 */
    ret = add_pci_capability(vgpu, PCI_CAP_ID_PM, NULL, 0);
    if (ret) {
        PCI_ERROR("init_pci_capabilities: failed to add PM capability\n");
        return ret;
    }
    
    /* 添加MSI能力 */
    ret = add_pci_capability(vgpu, PCI_CAP_ID_MSI, NULL, 0);
    if (ret) {
        PCI_ERROR("init_pci_capabilities: failed to add MSI capability\n");
        return ret;
    }
    
    return 0;
}

int add_pci_capability(struct shim_vgpu_dev *vgpu, u8 cap_id, const void *data, u8 data_size)
{
    /* 简化实现，只设置能力ID */
    u8 offset = 0x40 + cap_id * 4;  /* 简单的偏移计算 */
    
    if (!vgpu) {
        PCI_ERROR("add_pci_capability: invalid vgpu device\n");
        return -EINVAL;
    }
    
    if (offset + 3 >= PCI_CONFIG_SPACE_SIZE) {
        PCI_ERROR("add_pci_capability: no space for capability 0x%02x\n", cap_id);
        return -ENOSPC;
    }
    
    /* 写入能力结构 */
    pci_write_config_value(vgpu, offset, cap_id, 1);      /* 能力ID */
    pci_write_config_value(vgpu, offset + 1, 0, 1);       /* 下一个能力指针 */
    pci_write_config_value(vgpu, offset + 2, 0, 2);       /* 能力数据 */
    
    PCI_INFO("add_pci_capability: added capability 0x%02x at offset 0x%02x\n", cap_id, offset);
    
    return 0;
}

struct pci_capability *find_pci_capability(struct shim_vgpu_dev *vgpu, u8 cap_id)
{
    /* 简化实现，返回固定偏移 */
    u8 offset = 0x40 + cap_id * 4;
    
    if (!vgpu) {
        PCI_ERROR("find_pci_capability: invalid vgpu device\n");
        return NULL;
    }
    
    if (offset + 3 >= PCI_CONFIG_SPACE_SIZE) {
        return NULL;
    }
    
    /* 检查能力ID是否匹配 */
    if (pci_read_config_value(vgpu, offset, 1) == cap_id) {
        return (struct pci_capability *)&vgpu->pci_config[offset];
    }
    
    return NULL;
}

/* --- PCI设备信息管理函数 --- */

int set_pci_device_info(struct shim_vgpu_dev *vgpu, const struct pci_device_info *dev_info)
{
    if (!vgpu || !dev_info) {
        PCI_ERROR("set_pci_device_info: invalid parameters\n");
        return -EINVAL;
    }
    
    /* 写入设备ID和厂商ID */
    pci_write_config_value(vgpu, PCI_VENDOR_ID_OFFSET, dev_info->vendor_id, 2);
    pci_write_config_value(vgpu, PCI_DEVICE_ID_OFFSET, dev_info->device_id, 2);
    
    /* 写入命令寄存器默认值 */
    pci_write_config_value(vgpu, PCI_COMMAND_OFFSET, PCI_COMMAND_MEMORY_SPACE | PCI_COMMAND_IO_SPACE, 2);
    
    /* 写入状态寄存器默认值 */
    pci_write_config_value(vgpu, PCI_STATUS_OFFSET, 0x0010, 2); /* 使用直接值而非宏 */
    
    /* 写入版本ID */
    pci_write_config_value(vgpu, PCI_REVISION_ID_OFFSET, dev_info->revision_id, 1);
    
    /* 写入类代码 */
    pci_write_config_value(vgpu, PCI_CLASS_CODE_OFFSET, dev_info->class_code[0], 1);
    pci_write_config_value(vgpu, PCI_CLASS_CODE_OFFSET + 1, dev_info->class_code[1], 1);
    pci_write_config_value(vgpu, PCI_CLASS_OFFSET, dev_info->class_code[2], 1);
    
    /* 写入头类型 */
    pci_write_config_value(vgpu, PCI_HEADER_TYPE_OFFSET, dev_info->header_type, 1);
    
    /* 写入子系统ID */
    pci_write_config_value(vgpu, PCI_SUBSYSTEM_VENDOR_ID_OFFSET, dev_info->subsystem_vendor_id, 2);
    pci_write_config_value(vgpu, PCI_SUBSYSTEM_ID_OFFSET, dev_info->subsystem_id, 2);
    
    /* 写入中断信息 */
    pci_write_config_value(vgpu, PCI_INTERRUPT_LINE_OFFSET, dev_info->interrupt_line, 1);
    pci_write_config_value(vgpu, PCI_INTERRUPT_PIN_OFFSET, dev_info->interrupt_pin, 1);
    
    PCI_INFO("set_pci_device_info: device info set - VID:0x%04x, DID:0x%04x, Class:0x%06x\n",
             dev_info->vendor_id, dev_info->device_id,
             (dev_info->class_code[2] << 16) | (dev_info->class_code[1] << 8) | dev_info->class_code[0]);
    
    return 0;
}

int get_pci_device_info(struct shim_vgpu_dev *vgpu, struct pci_device_info *dev_info)
{
    if (!vgpu || !dev_info) {
        PCI_ERROR("get_pci_device_info: invalid parameters\n");
        return -EINVAL;
    }
    
    /* 读取设备ID和厂商ID */
    dev_info->vendor_id = (u16)pci_read_config_value(vgpu, PCI_VENDOR_ID_OFFSET, 2);
    dev_info->device_id = (u16)pci_read_config_value(vgpu, PCI_DEVICE_ID_OFFSET, 2);
    
    /* 读取版本ID */
    dev_info->revision_id = (u8)pci_read_config_value(vgpu, PCI_REVISION_ID_OFFSET, 1);
    
    /* 读取类代码 */
    dev_info->class_code[0] = (u8)pci_read_config_value(vgpu, PCI_CLASS_CODE_OFFSET, 1);
    dev_info->class_code[1] = (u8)pci_read_config_value(vgpu, PCI_CLASS_CODE_OFFSET + 1, 1);
    dev_info->class_code[2] = (u8)pci_read_config_value(vgpu, PCI_CLASS_OFFSET, 1);
    
    /* 读取头类型 */
    dev_info->header_type = (u8)pci_read_config_value(vgpu, PCI_HEADER_TYPE_OFFSET, 1);
    
    /* 读取子系统ID */
    dev_info->subsystem_vendor_id = (u16)pci_read_config_value(vgpu, PCI_SUBSYSTEM_VENDOR_ID_OFFSET, 2);
    dev_info->subsystem_id = (u16)pci_read_config_value(vgpu, PCI_SUBSYSTEM_ID_OFFSET, 2);
    
    /* 读取中断信息 */
    dev_info->interrupt_line = (u8)pci_read_config_value(vgpu, PCI_INTERRUPT_LINE_OFFSET, 1);
    dev_info->interrupt_pin = (u8)pci_read_config_value(vgpu, PCI_INTERRUPT_PIN_OFFSET, 1);
    
    return 0;
}

/* --- PCI调试和诊断函数 --- */

void dump_pci_config_space(struct shim_vgpu_dev *vgpu)
{
    int i, j;
    
    if (!vgpu) {
        PCI_ERROR("dump_pci_config_space: invalid vgpu device\n");
        return;
    }
    
    mutex_lock(&vgpu->lock);
    
    /* pci_config 是数组成员，不需要NULL检查 */
    
    PCI_INFO("dump_pci_config_space: PCI config space for vGPU %s\n", vgpu->name);
    PCI_INFO("  Offset 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\n");
    
    for (i = 0; i < PCI_CONFIG_SPACE_SIZE; i += 16) {
        char line[64];
        int pos = 0;
        
        pos += sprintf(line + pos, "  %04x  ", i);
        
        for (j = 0; j < 16; j++) {
            if (i + j < PCI_CONFIG_SPACE_SIZE) {
                pos += sprintf(line + pos, "%02x ", vgpu->pci_config[i + j]);
            } else {
                pos += sprintf(line + pos, "   ");
            }
        }
        
        PCI_INFO("%s\n", line);
    }
    
    mutex_unlock(&vgpu->lock);
}

void dump_pci_bars(struct shim_vgpu_dev *vgpu)
{
    int i;
    
    if (!vgpu) {
        PCI_ERROR("dump_pci_bars: invalid vgpu device\n");
        return;
    }
    
    PCI_INFO("dump_pci_bars: PCI BAR information for vGPU %s\n", vgpu->name);
    PCI_INFO("  BAR | Size      | Address   | Flags | Active\n");
    PCI_INFO("  ----+-----------+-----------+-------+--------\n");
    
    for (i = 0; i < PCI_BAR_COUNT; i++) {
        struct vgpu_bar_info *bar = &vgpu->bars[i];
        
        PCI_INFO("  %d   | 0x%08llx | 0x%08llx | 0x%04x | %s\n",
                 i, bar->size, bar->guest_phys_addr, bar->flags,
                 bar->active ? "Yes" : "No");
    }
}

int validate_pci_config_space(struct shim_vgpu_dev *vgpu)
{
    struct pci_device_info dev_info;
    u16 vendor_id, device_id;
    u32 class_code;
    int ret;
    
    if (!vgpu) {
        PCI_ERROR("validate_pci_config_space: invalid vgpu device\n");
        return -EINVAL;
    }
    
    ret = get_pci_device_info(vgpu, &dev_info);
    if (ret) {
        PCI_ERROR("validate_pci_config_space: failed to get device info\n");
        return ret;
    }
    
    vendor_id = dev_info.vendor_id;
    device_id = dev_info.device_id;
    class_code = (dev_info.class_code[2] << 16) | (dev_info.class_code[1] << 8) | dev_info.class_code[0];
    
    /* 验证厂商ID */
    if (vendor_id == 0xFFFF || vendor_id == 0x0000) {
        PCI_ERROR("validate_pci_config_space: invalid vendor ID 0x%04x\n", vendor_id);
        return -EINVAL;
    }
    
    /* 验证设备ID */
    if (device_id == 0xFFFF || device_id == 0x0000) {
        PCI_ERROR("validate_pci_config_space: invalid device ID 0x%04x\n", device_id);
        return -EINVAL;
    }
    
    /* 验证类代码 */
    if (class_code == 0x000000) {
        PCI_ERROR("validate_pci_config_space: invalid class code 0x%06x\n", class_code);
        return -EINVAL;
    }
    
    PCI_INFO("validate_pci_config_space: validation passed - VID:0x%04x, DID:0x%04x, Class:0x%06x\n",
             vendor_id, device_id, class_code);
    
    return 0;
}

/* --- 辅助函数实现 --- */

static u32 pci_size_to_mask(u32 size)
{
    /* 计算大小的掩码形式 */
    u32 mask = size - 1;
    
    /* 确保掩码是连续的1 */
    mask |= mask >> 1;
    mask |= mask >> 2;
    mask |= mask >> 4;
    mask |= mask >> 8;
    mask |= mask >> 16;
    
    /* 取反并加1得到大小掩码 */
    return ~mask + 1;
}

static int pci_bar_is_64bit(u32 bar_value)
{
    /* 检查BAR是否为64位 */
    return (bar_value & PCI_BAR_TYPE_64BIT_MEM) == PCI_BAR_TYPE_64BIT_MEM;
}

static void pci_write_config_value(struct shim_vgpu_dev *vgpu, u32 offset, u32 value, u32 size)
{
    if (!vgpu) {
        return;
    }
    /* pci_config 是数组成员，不需要NULL检查 */
    
    switch (size) {
    case 1:
        vgpu->pci_config[offset] = (u8)(value & 0xFF);
        break;
    case 2:
        vgpu->pci_config[offset] = (u8)(value & 0xFF);
        vgpu->pci_config[offset + 1] = (u8)((value >> 8) & 0xFF);
        break;
    case 4:
        vgpu->pci_config[offset] = (u8)(value & 0xFF);
        vgpu->pci_config[offset + 1] = (u8)((value >> 8) & 0xFF);
        vgpu->pci_config[offset + 2] = (u8)((value >> 16) & 0xFF);
        vgpu->pci_config[offset + 3] = (u8)((value >> 24) & 0xFF);
        break;
    default:
        break;
    }
}

static u32 pci_read_config_value(struct shim_vgpu_dev *vgpu, u32 offset, u32 size)
{
    u32 value = 0;
    
    if (!vgpu) {
        return 0;
    }
    /* pci_config 是数组成员，不需要NULL检查 */
    
    switch (size) {
    case 1:
        value = vgpu->pci_config[offset];
        break;
    case 2:
        value = vgpu->pci_config[offset] |
                (vgpu->pci_config[offset + 1] << 8);
        break;
    case 4:
        value = vgpu->pci_config[offset] |
                (vgpu->pci_config[offset + 1] << 8) |
                (vgpu->pci_config[offset + 2] << 16) |
                (vgpu->pci_config[offset + 3] << 24);
        break;
    default:
        break;
    }
    
    return value;
}

static int pci_validate_bar_access(struct shim_vgpu_dev *vgpu, int bar_num)
{
    if (!vgpu || bar_num < 0 || bar_num >= PCI_BAR_COUNT) {
        return -EINVAL;
    }
    
    if (vgpu->bars[bar_num].size == 0) {
        return -ENODEV;
    }
    
    if (!vgpu->bars[bar_num].active) {
        return -EACCES;
    }
    
    return 0;
}

static void pci_update_command_reg(struct shim_vgpu_dev *vgpu, u16 new_value)
{
    u16 old_value;
    
    old_value = (u16)pci_read_config_value(vgpu, PCI_COMMAND_OFFSET, 2);
    
    /* 更新命令寄存器 */
    pci_write_config_value(vgpu, PCI_COMMAND_OFFSET, new_value, 2);
    
    PCI_DEBUG("pci_update_command_reg: command register changed from 0x%04x to 0x%04x\n",
              old_value, new_value);
    
    /* 根据命令寄存器变化更新设备状态 */
    if ((old_value & PCI_COMMAND_MEMORY_SPACE) != (new_value & PCI_COMMAND_MEMORY_SPACE)) {
        PCI_INFO("pci_update_command_reg: memory space %s\n",
                 (new_value & PCI_COMMAND_MEMORY_SPACE) ? "enabled" : "disabled");
    }
    
    if ((old_value & PCI_COMMAND_BUS_MASTER) != (new_value & PCI_COMMAND_BUS_MASTER)) {
        PCI_INFO("pci_update_command_reg: bus master %s\n",
                 (new_value & PCI_COMMAND_BUS_MASTER) ? "enabled" : "disabled");
    }
}

static void pci_update_bar_reg(struct shim_vgpu_dev *vgpu, int bar_num, u32 value)
{
    struct vgpu_bar_info *bar = &vgpu->bars[bar_num];
    u64 new_address;
    
    /* 如果写入值为全1，返回大小掩码 */
    if (value == 0xFFFFFFFF) {
        u32 size_mask = pci_size_to_mask(bar->size) | bar->flags;
        pci_write_config_value(vgpu, PCI_BAR0_OFFSET + bar_num * 4, size_mask, 4);
        return;
    }
    
    /* 提取地址部分 */
    new_address = value & ~0xF;  /* 清除低4位标志 */
    
    /* 如果是64位BAR，需要读取高32位 */
    if (bar->flags == PCI_BAR_TYPE_64BIT_MEM && bar_num + 1 < PCI_BAR_COUNT) {
        u32 bar_high = (u32)pci_read_config_value(vgpu, PCI_BAR0_OFFSET + (bar_num + 1) * 4, 4);
        new_address |= ((u64)bar_high << 32);
    }
    
    /* 更新BAR地址 */
    update_pci_bar_address(vgpu, bar_num, new_address);
}