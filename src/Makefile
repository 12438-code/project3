# vGPU-Shim-Mdev 源代码目录Makefile
# 管理所有子模块的编译

# 包含父目录的配置
include $(src)/../Makefile

# 子目录列表
SUB_DIRS := core pci mmio registry hal

# 默认目标
all: $(SUB_DIRS)

# 清理目标
clean:
	@for dir in $(SUB_DIRS); do \
		$(MAKE) -C $$dir clean; \
	done

# 子目录构建规则
$(SUB_DIRS):
	$(MAKE) -C $@

# 依赖关系
core: pci mmio registry hal
pci: hal
mmio: hal
registry: core hal
hal:

# 安装目标
install: all
	@for dir in $(SUB_DIRS); do \
		$(MAKE) -C $$dir install; \
	done

# 卸载目标
uninstall:
	@for dir in $(SUB_DIRS); do \
		$(MAKE) -C $$dir uninstall; \
	done

# 检查代码风格
check:
	@for dir in $(SUB_DIRS); do \
		$(MAKE) -C $$dir check; \
	done

# 帮助信息
help:
	@echo "Available targets:"
	@echo "  all       - Build all subdirectories"
	@echo "  clean     - Clean all subdirectories"
	@echo "  install   - Install all subdirectories"
	@echo "  uninstall - Uninstall all subdirectories"
	@echo "  check     - Check code style in all subdirectories"
	@echo "  help      - Show this help"

# 声明伪目标
.PHONY: all clean install uninstall check help $(SUB_DIRS)