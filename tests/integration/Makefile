# VGPU Shim集成测试Makefile

# 包含内核构建配置
ccflags-y := -I$(src)/../../include -I$(src)/..
ccflags-y += -Wall -Wextra -Werror -DDEBUG

# 集成测试目标
obj-m += integration_test.o

# 集成测试模块
integration_test-y := integration_test.c ../test_utils.c
integration_test-objs := integration_test.o ../test_utils.o

# 默认构建目标
all:
	@echo "构建集成测试模块..."
	$(MAKE) -C $(KDIR) M=$(PWD) modules

# 清理目标
clean:
	@echo "清理集成测试文件..."
	$(MAKE) -C $(KDIR) M=$(PWD) clean
	rm -f *.symvers *.order

# 安装测试模块
install:
	@echo "安装集成测试模块..."
	$(MAKE) -C $(KDIR) M=$(PWD) modules_install

# 运行集成测试
test: all
	@echo "运行集成测试..."
	@echo "加载集成测试模块..."
	sudo insmod integration_test.ko
	@echo "卸载集成测试模块..."
	sudo rmmod integration_test

# 帮助信息
help:
	@echo "VGPU Shim集成测试构建系统"
	@echo ""
	@echo "可用目标:"
	@echo "  all      - 构建集成测试模块"
	@echo "  clean    - 清理构建文件"
	@echo "  install  - 安装测试模块"
	@echo "  test     - 运行集成测试"
	@echo "  help     - 显示此帮助信息"