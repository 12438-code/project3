# PCI module Makefile

obj-m := shim_pci.o

shim_pci-objs := \
    shim_pci.o

ccflags-y += \
    -I$(src)/../../include \
    -I$(src)

# 添加调试标志
ifdef CONFIG_VGPU_SHIM_DEBUG
ccflags-y += -DCONFIG_VGPU_SHIM_DEBUG
endif