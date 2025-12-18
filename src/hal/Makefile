# HAL module Makefile

obj-m := hal_common.o

hal_common-objs := \
    hal_common.o

# 根据配置选择HAL实现
ifeq ($(CONFIG_VGPU_SHIM_MOCK), y)
hal_common-objs += hal_mock.o
else
hal_common-objs += hal_real.o
endif

ccflags-y += \
    -I$(src)/../../include \
    -I$(src)

# 添加调试标志
ifdef CONFIG_VGPU_SHIM_DEBUG
ccflags-y += -DCONFIG_VGPU_SHIM_DEBUG
endif