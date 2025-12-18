/**
 * @file shim_pci.h
 * @brief vGPU-Shim-Mdev PCI配置空间模拟接口定义
 * 
 * 本文件定义了vGPU-Shim-Mdev项目的PCI配置空间模拟接口，
 * 包括PCI配置空间结构、BAR管理和相关操作函数。
 * 
 * @author vGPU-Shim-Mdev开发团队
 * @version 1.0
 * @date 2025
 */

#ifndef _SHIM_PCI_H_
#define _SHIM_PCI_H_

#include <linux/pci.h>
#include <linux/types.h>
#include <linux/mutex.h>
#include "../../include/shim_core.h"

/* PCI配置空间相关常量 */
#define PCI_CONFIG_SPACE_SIZE    256
#define PCI_BAR_COUNT            6
#define PCI_CAP_LIST_OFFSET      0x34

/* PCI配置空间寄存器偏移 */
#define PCI_VENDOR_ID_OFFSET     0x00
#define PCI_DEVICE_ID_OFFSET     0x02
#define PCI_COMMAND_OFFSET       0x04
#define PCI_STATUS_OFFSET        0x06
#define PCI_REVISION_ID_OFFSET   0x08
#define PCI_CLASS_CODE_OFFSET    0x09
#define PCI_CLASS_OFFSET         0x0B
#define PCI_HEADER_TYPE_OFFSET   0x0E
#define PCI_BIST_OFFSET          0x0F

/* BAR寄存器偏移 */
#define PCI_BAR0_OFFSET          0x10
#define PCI_BAR1_OFFSET          0x14
#define PCI_BAR2_OFFSET          0x18
#define PCI_BAR3_OFFSET          0x1C
#define PCI_BAR4_OFFSET          0x20
#define PCI_BAR5_OFFSET          0x24

/* 其他重要寄存器 */
#define PCI_SUBSYSTEM_VENDOR_ID_OFFSET 0x2C
#define PCI_SUBSYSTEM_ID_OFFSET        0x2E
#define PCI_ROM_BASE_OFFSET            0x30
#define PCI_CAPABILITY_PTR_OFFSET      0x34
#define PCI_INTERRUPT_LINE_OFFSET       0x3C
#define PCI_INTERRUPT_PIN_OFFSET        0x3D

/* PCI命令寄存器位定义 */
#define PCI_COMMAND_IO_SPACE        0x0001
#define PCI_COMMAND_MEMORY_SPACE    0x0002
#define PCI_COMMAND_BUS_MASTER     0x0004
#define PCI_COMMAND_SPECIAL_CYCLES  0x0008
#define PCI_COMMAND_MEMORY_WR_INV   0x0010
#define PCI_COMMAND_VGA_SNOOP      0x0020
#define PCI_COMMAND_PARITY_ERROR   0x0040
#define PCI_COMMAND_WAIT_CYCLE     0x0080
#define PCI_COMMAND_SERR_ENABLE    0x0100
#define PCI_COMMAND_FAST_BACK_TO_BACK 0x0200

/* PCI状态寄存器位定义 - 使用内核标准定义，避免冲突 */
/* 注意：这些宏在内核头文件中已定义，这里注释掉以避免重定义警告 */
/*
#define PCI_STATUS_INTERRUPT_STATUS  0x0008
#define PCI_STATUS_CAPABILITIES_LIST 0x0010
#define PCI_STATUS_66MHZ_CAPABLE     0x0020
#define PCI_STATUS_FAST_BACK_TO_BACK 0x0080
#define PCI_STATUS_MASTER_PARITY_ERROR 0x0100
#define PCI_STATUS_DEVSEL_MASK       0x0600
#define PCI_STATUS_SIG_TARGET_ABORT  0x0800
#define PCI_STATUS_REC_TARGET_ABORT  0x1000
#define PCI_STATUS_REC_MASTER_ABORT  0x2000
#define PCI_STATUS_SIG_SYSTEM_ERROR 0x4000
#define PCI_STATUS_DETECTED_PARITY_ERROR 0x8000
*/

/* BAR类型定义 */
#define PCI_BAR_TYPE_32BIT_MEM    0x00000000
#define PCI_BAR_TYPE_64BIT_MEM    0x00000004
#define PCI_BAR_TYPE_IO           0x00000001

/* 模拟的物理显卡设备ID和厂商ID */
#define MOCK_PCI_VENDOR_ID        0x10DE  /* NVIDIA */
#define MOCK_PCI_DEVICE_ID        0x1234  /* 模拟设备ID */
#define MOCK_PCI_SUBSYSTEM_VENDOR_ID 0x10DE
#define MOCK_PCI_SUBSYSTEM_ID     0x5678

/* 模拟的BAR大小 - 基于NVIDIA RTX 3060 Mobile实际硬件 */
#define MOCK_BAR0_SIZE            (16 * 1024 * 1024)   /* 16MB - 32-bit, non-prefetchable */
#define MOCK_BAR1_SIZE            (8ULL * 1024 * 1024 * 1024)  /* 8GB - 64-bit, prefetchable */
#define MOCK_BAR2_SIZE            (32 * 1024 * 1024)  /* 32MB - 64-bit, prefetchable */
#define MOCK_BAR3_SIZE            0
#define MOCK_BAR4_SIZE            0
#define MOCK_BAR5_SIZE            0

/* PCI能力结构 */
struct pci_capability {
    u8 id;
    u8 next;
    u16 data[0];  /* 变长数据 */
};

/* PCI配置空间管理结构 */
struct pci_config_space {
    u8 config[PCI_CONFIG_SPACE_SIZE];  /* 配置空间数据 */
    struct mutex lock;                  /* 配置空间访问锁 */
    bool initialized;                   /* 是否已初始化 */
    
    /* BAR信息 */
    struct {
        u64 size;           /* BAR大小 */
        u64 address;        /* BAR地址 */
        u32 flags;          /* BAR标志 */
        bool is_64bit;      /* 是否为64位BAR */
        bool active;        /* 是否激活 */
    } bars[PCI_BAR_COUNT];
    
    /* 能力链表 */
    struct {
        u8 offset;          /* 第一个能力结构偏移 */
        struct pci_capability *caps[16];  /* 能力结构指针数组 */
        u8 count;           /* 能力结构数量 */
    } capabilities;
};

/* PCI设备信息结构 */
struct pci_device_info {
    u16 vendor_id;
    u16 device_id;
    u16 subsystem_vendor_id;
    u16 subsystem_id;
    u8 revision_id;
    u8 class_code[3];
    u8 header_type;
    u8 interrupt_pin;
    u8 interrupt_line;
};

/* PCI访问结果枚举 */
enum pci_access_result {
    PCI_ACCESS_SUCCESS = 0,
    PCI_ACCESS_ERROR = -1,
    PCI_ACCESS_INVALID_OFFSET = -2,
    PCI_ACCESS_INVALID_SIZE = -3,
    PCI_ACCESS_BAR_NOT_MAPPED = -4,
    PCI_ACCESS_READONLY = -5,
};

/* PCI配置空间读写回调函数类型 */
typedef enum pci_access_result (*pci_config_read_cb_t)(
    struct shim_vgpu_dev *vgpu,
    u32 offset,
    u32 size,
    void *data
);

typedef enum pci_access_result (*pci_config_write_cb_t)(
    struct shim_vgpu_dev *vgpu,
    u32 offset,
    u32 size,
    const void *data
);

/* --- PCI配置空间管理函数 --- */

/**
 * @brief 初始化PCI配置空间
 * 
 * 初始化vGPU设备的PCI配置空间，设置标准的PCI配置寄存器。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int init_pci_config_space(struct shim_vgpu_dev *vgpu);

/**
 * @brief 清理PCI配置空间
 * 
 * 清理vGPU设备的PCI配置空间相关资源。
 * 
 * @param vgpu vGPU设备指针
 */
void cleanup_pci_config_space(struct shim_vgpu_dev *vgpu);

/**
 * @brief 重置PCI配置空间
 * 
 * 重置PCI配置空间到初始状态。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int reset_pci_config_space(struct shim_vgpu_dev *vgpu);

/**
 * @brief 读取PCI配置空间
 * 
 * 从指定偏移读取PCI配置空间数据。
 * 
 * @param vgpu vGPU设备指针
 * @param offset 读取偏移
 * @param data 读取数据缓冲区
 * @param size 读取大小
 * @return 成功返回0，失败返回负错误码
 */
int pci_config_read(struct shim_vgpu_dev *vgpu, u32 offset, void *data, u32 size);

/**
 * @brief 写入PCI配置空间
 * 
 * 向指定偏移写入PCI配置空间数据。
 * 
 * @param vgpu vGPU设备指针
 * @param offset 写入偏移
 * @param data 写入数据
 * @param size 写入大小
 * @return 成功返回0，失败返回负错误码
 */
int pci_config_write(struct shim_vgpu_dev *vgpu, u32 offset, const void *data, u32 size);

/* --- PCI BAR管理函数 --- */

/**
 * @brief 初始化PCI BAR
 * 
 * 初始化vGPU设备的PCI BAR配置。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int init_pci_bars(struct shim_vgpu_dev *vgpu);

/**
 * @brief 映射PCI BAR
 * 
 * 映射指定的PCI BAR到Guest地址空间。
 * 
 * @param vgpu vGPU设备指针
 * @param bar_num BAR编号(0-5)
 * @return 成功返回0，失败返回负错误码
 */
int map_pci_bar(struct shim_vgpu_dev *vgpu, int bar_num);

/**
 * @brief 取消映射PCI BAR
 * 
 * 取消映射指定的PCI BAR。
 * 
 * @param vgpu vGPU设备指针
 * @param bar_num BAR编号(0-5)
 */
void unmap_pci_bar(struct shim_vgpu_dev *vgpu, int bar_num);

/**
 * @brief 获取BAR信息
 * 
 * 获取指定BAR的详细信息。
 * 
 * @param vgpu vGPU设备指针
 * @param bar_num BAR编号(0-5)
 * @return 成功返回BAR信息指针，失败返回NULL
 */
struct vgpu_bar_info *get_pci_bar_info(struct shim_vgpu_dev *vgpu, int bar_num);

/**
 * @brief 更新BAR地址
 * 
 * 更新指定BAR的地址映射。
 * 
 * @param vgpu vGPU设备指针
 * @param bar_num BAR编号(0-5)
 * @param address 新的BAR地址
 * @return 成功返回0，失败返回负错误码
 */
int update_pci_bar_address(struct shim_vgpu_dev *vgpu, int bar_num, u64 address);

/* --- PCI能力管理函数 --- */

/**
 * @brief 初始化PCI能力结构
 * 
 * 初始化vGPU设备的PCI能力结构。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int init_pci_capabilities(struct shim_vgpu_dev *vgpu);

/**
 * @brief 添加PCI能力
 * 
 * 向PCI配置空间添加新的能力结构。
 * 
 * @param vgpu vGPU设备指针
 * @param cap_id 能力ID
 * @param data 能力数据
 * @param data_size 数据大小
 * @return 成功返回0，失败返回负错误码
 */
int add_pci_capability(struct shim_vgpu_dev *vgpu, u8 cap_id, const void *data, u8 data_size);

/**
 * @brief 查找PCI能力
 * 
 * 在PCI配置空间中查找指定的能力结构。
 * 
 * @param vgpu vGPU设备指针
 * @param cap_id 能力ID
 * @return 成功返回能力结构指针，失败返回NULL
 */
struct pci_capability *find_pci_capability(struct shim_vgpu_dev *vgpu, u8 cap_id);

/* --- PCI设备信息管理函数 --- */

/**
 * @brief 设置PCI设备信息
 * 
 * 设置vGPU设备的PCI设备信息。
 * 
 * @param vgpu vGPU设备指针
 * @param dev_info 设备信息指针
 * @return 成功返回0，失败返回负错误码
 */
int set_pci_device_info(struct shim_vgpu_dev *vgpu, const struct pci_device_info *dev_info);

/**
 * @brief 获取PCI设备信息
 * 
 * 获取vGPU设备的PCI设备信息。
 * 
 * @param vgpu vGPU设备指针
 * @param dev_info 输出设备信息指针
 * @return 成功返回0，失败返回负错误码
 */
int get_pci_device_info(struct shim_vgpu_dev *vgpu, struct pci_device_info *dev_info);

/* --- PCI调试和诊断函数 --- */

/**
 * @brief 转储PCI配置空间
 * 
 * 打印vGPU设备的完整PCI配置空间内容，用于调试。
 * 
 * @param vgpu vGPU设备指针
 */
void dump_pci_config_space(struct shim_vgpu_dev *vgpu);

/**
 * @brief 转储PCI BAR信息
 * 
 * 打印vGPU设备的BAR信息，用于调试。
 * 
 * @param vgpu vGPU设备指针
 */
void dump_pci_bars(struct shim_vgpu_dev *vgpu);

/**
 * @brief 验证PCI配置空间
 * 
 * 验证PCI配置空间的完整性和正确性。
 * 
 * @param vgpu vGPU设备指针
 * @return 成功返回0，失败返回负错误码
 */
int validate_pci_config_space(struct shim_vgpu_dev *vgpu);

#endif /* _SHIM_PCI_H_ */