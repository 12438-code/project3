# MMIO module Makefile

obj-m := shim_mmio.o

shim_mmio-objs := \
    shim_mmio.o

ccflags-y += \
    -I$(src)/../../include \
    -I$(src)

# 添加调试标志
ifdef CONFIG_VGPU_SHIM_DEBUG
ccflags-y += -DCONFIG_VGPU_SHIM_DEBUG
endif