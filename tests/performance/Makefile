# VGPU Shim性能测试Makefile

# 包含内核构建配置
ccflags-y := -I$(src)/../../include -I$(src)/..
ccflags-y += -Wall -Wextra -Werror -DDEBUG

# 性能测试目标
obj-m += performance_test.o
obj-m += stress_test.o

# 性能测试模块
performance_test-y := performance_test.c ../test_utils.c
performance_test-objs := performance_test.o ../test_utils.o

# 压力测试模块
stress_test-y := stress_test.c ../test_utils.c
stress_test-objs := stress_test.o ../test_utils.o

# 默认构建目标
all:
	@echo "构建性能测试模块..."
	$(MAKE) -C $(KDIR) M=$(PWD) modules

# 清理目标
clean:
	@echo "清理性能测试文件..."
	$(MAKE) -C $(KDIR) M=$(PWD) clean
	rm -f *.symvers *.order

# 安装测试模块
install:
	@echo "安装性能测试模块..."
	$(MAKE) -C $(KDIR) M=$(PWD) modules_install

# 运行性能测试
test: all
	@echo "运行性能测试..."
	@echo "加载性能测试模块..."
	sudo insmod performance_test.ko
	@echo "卸载性能测试模块..."
	sudo rmmod performance_test

# 运行压力测试
stress: all
	@echo "运行压力测试..."
	@echo "加载压力测试模块..."
	sudo insmod stress_test.ko
	@echo "等待压力测试完成..."
	sleep 30
	@echo "卸载压力测试模块..."
	sudo rmmod stress_test

# 运行所有性能相关测试
all-tests: test stress

# 帮助信息
help:
	@echo "VGPU Shim性能测试构建系统"
	@echo ""
	@echo "可用目标:"
	@echo "  all        - 构建所有性能测试模块"
	@echo "  clean      - 清理构建文件"
	@echo "  install    - 安装测试模块"
	@echo "  test       - 运行性能测试"
	@echo "  stress     - 运行压力测试"
	@echo "  all-tests  - 运行所有性能相关测试"
	@echo "  help       - 显示此帮助信息"