# VGPU Shim单元测试Makefile

# 包含内核构建配置
ccflags-y := -I$(src)/../../include -I$(src)/..
ccflags-y += -Wall -Wextra -Werror -DDEBUG

# 单元测试目标
obj-m += hal_mock_test.o
obj-m += pci_test.o
obj-m += core_test.o
obj-m += mmio_test.o
obj-m += test_utils.o

# 测试工具
test_utils-y := ../test_utils.c

# HAL接口测试
hal_mock_test-y := hal_mock_test.c ../test_utils.c
hal_mock_test-objs := hal_mock_test.o ../test_utils.o

# PCI配置空间测试
pci_test-y := pci_test.c ../test_utils.c
pci_test-objs := pci_test.o ../test_utils.o

# 生命周期管理测试
core_test-y := core_test.c ../test_utils.c
core_test-objs := core_test.o ../test_utils.o

# MMIO拦截测试
mmio_test-y := mmio_test.c ../test_utils.c
mmio_test-objs := mmio_test.o ../test_utils.o

# 默认构建目标
all:
	@echo "构建单元测试模块..."
	$(MAKE) -C $(KDIR) M=$(PWD) modules

# 清理目标
clean:
	@echo "清理单元测试文件..."
	$(MAKE) -C $(KDIR) M=$(PWD) clean
	rm -f *.symvers *.order

# 安装测试模块
install:
	@echo "安装单元测试模块..."
	$(MAKE) -C $(KDIR) M=$(PWD) modules_install

# 运行单元测试
test: all
	@echo "运行单元测试..."
	@for module in hal_mock_test pci_test core_test mmio_test; do \
		echo "加载测试模块: $$module"; \
		sudo insmod $$module.ko; \
		echo "卸载测试模块: $$module"; \
		sudo rmmod $$module; \
	done

# 帮助信息
help:
	@echo "VGPU Shim单元测试构建系统"
	@echo ""
	@echo "可用目标:"
	@echo "  all      - 构建所有单元测试模块"
	@echo "  clean    - 清理构建文件"
	@echo "  install  - 安装测试模块"
	@echo "  test     - 运行单元测试"
	@echo "  help     - 显示此帮助信息"