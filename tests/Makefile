# VGPU Shim测试框架Makefile
# 支持单元测试、集成测试、性能测试和验证脚本

# 默认目标
.PHONY: all clean test unit integration performance validate help

# 包含内核构建配置
include ../Makefile

# 测试目录定义
UNIT_DIR := unit
INTEGRATION_DIR := integration
PERFORMANCE_DIR := performance
SCRIPTS_DIR := scripts
DOCS_DIR := docs

# 测试目标
all: unit_tests integration_tests performance_tests

# 构建所有测试
unit_tests:
	@echo "构建单元测试..."
	$(MAKE) -C $(UNIT_DIR)

integration_tests:
	@echo "构建集成测试..."
	$(MAKE) -C $(INTEGRATION_DIR)

performance_tests:
	@echo "构建性能测试..."
	$(MAKE) -C $(PERFORMANCE_DIR)

# 运行所有测试
test: all
	@echo "运行所有测试..."
	./$(SCRIPTS_DIR)/run_tests.sh

# 运行特定类型的测试
unit: unit_tests
	@echo "运行单元测试..."
	./$(SCRIPTS_DIR)/run_tests.sh unit

integration: integration_tests
	@echo "运行集成测试..."
	./$(SCRIPTS_DIR)/run_tests.sh integration

performance: performance_tests
	@echo "运行性能测试..."
	./$(SCRIPTS_DIR)/run_tests.sh performance

# 验证脚本
validate:
	@echo "运行验证脚本..."
	./$(SCRIPTS_DIR)/validate_build.sh
	./$(SCRIPTS_DIR)/validate_load.sh
	./$(SCRIPTS_DIR)/validate_functionality.sh

validate-build:
	@echo "验证构建..."
	./$(SCRIPTS_DIR)/validate_build.sh

validate-load:
	@echo "验证模块加载..."
	./$(SCRIPTS_DIR)/validate_load.sh

validate-functionality:
	@echo "验证功能..."
	./$(SCRIPTS_DIR)/validate_functionality.sh

# 生成测试覆盖率报告
coverage:
	@echo "生成测试覆盖率报告..."
	./$(SCRIPTS_DIR)/generate_coverage.sh

# 清理测试文件
clean:
	@echo "清理测试文件..."
	$(MAKE) -C $(UNIT_DIR) clean
	$(MAKE) -C $(INTEGRATION_DIR) clean
	$(MAKE) -C $(PERFORMANCE_DIR) clean
	rm -f *.log *.out *.coverage

# 帮助信息
help:
	@echo "VGPU Shim测试框架"
	@echo ""
	@echo "可用目标:"
	@echo "  all              - 构建所有测试"
	@echo "  test             - 运行所有测试"
	@echo "  unit             - 构建并运行单元测试"
	@echo "  integration      - 构建并运行集成测试"
	@echo "  performance      - 构建并运行性能测试"
	@echo "  validate         - 运行所有验证脚本"
	@echo "  validate-build   - 验证构建"
	@echo "  validate-load    - 验证模块加载"
	@echo "  validate-functionality - 验证功能"
	@echo "  coverage         - 生成测试覆盖率报告"
	@echo "  clean            - 清理测试文件"
	@echo "  help             - 显示此帮助信息"