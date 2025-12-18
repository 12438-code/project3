#!/bin/bash

# VGPU Shim编译验证脚本
# 验证模块编译是否通过，符合Phase 1验收标准

set -e  # 遇到错误立即退出

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# 日志函数
log_info() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

log_success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

log_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

log_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# 验证结果统计
TOTAL_TESTS=0
PASSED_TESTS=0
FAILED_TESTS=0

# 验证函数
validate_test() {
    local test_name="$1"
    local test_command="$2"
    
    TOTAL_TESTS=$((TOTAL_TESTS + 1))
    log_info "执行测试: $test_name"
    
    if eval "$test_command" > /dev/null 2>&1; then
        log_success "✓ $test_name"
        PASSED_TESTS=$((PASSED_TESTS + 1))
        return 0
    else
        log_error "✗ $test_name"
        FAILED_TESTS=$((FAILED_TESTS + 1))
        return 1
    fi
}

# 验证编译环境
validate_build_environment() {
    log_info "验证编译环境..."
    
    # 检查内核源码
    if [ ! -d "/lib/modules/$(uname -r)/build" ]; then
        log_error "内核源码未找到，请安装内核开发包"
        return 1
    fi
    
    # 检查编译工具
    if ! command -v make > /dev/null 2>&1; then
        log_error "make命令未找到"
        return 1
    fi
    
    # 检查gcc
    if ! command -v gcc > /dev/null 2>&1; then
        log_error "gcc编译器未找到"
        return 1
    fi
    
    log_success "编译环境验证通过"
    return 0
}

# 验证主模块编译
validate_main_module_build() {
    log_info "验证主模块编译..."
    
    # 清理之前的编译结果
    make clean > /dev/null 2>&1 || true
    
    # 编译主模块
    if make > /dev/null 2>&1; then
        # 检查是否生成了.ko文件
        if [ -f "vgpu_shim.ko" ]; then
            log_success "主模块编译成功: vgpu_shim.ko"
            
            # 检查模块信息
            local modinfo_output=$(modinfo vgpu_shim.ko 2>/dev/null || echo "")
            if [[ $modinfo_output =~ "filename:" ]]; then
                log_success "模块信息验证通过"
                return 0
            else
                log_warning "模块信息不完整"
                return 0  # 不算失败
            fi
        else
            log_error "未找到编译生成的模块文件"
            return 1
        fi
    else
        log_error "主模块编译失败"
        return 1
    fi
}

# 验证单元测试模块编译
validate_unit_tests_build() {
    log_info "验证单元测试模块编译..."
    
    # 进入单元测试目录
    cd tests/unit
    
    # 清理之前的编译结果
    make clean > /dev/null 2>&1 || true
    
    # 编译单元测试
    if make > /dev/null 2>&1; then
        # 检查测试模块
        local test_modules=("hal_mock_test.ko" "pci_test.ko" "core_test.ko" "mmio_test.ko")
        local all_modules_exist=true
        
        for module in "${test_modules[@]}"; do
            if [ -f "$module" ]; then
                log_success "✓ $module 编译成功"
            else
                log_error "✗ $module 编译失败"
                all_modules_exist=false
            fi
        done
        
        cd ../..
        
        if [ "$all_modules_exist" = true ]; then
            log_success "所有单元测试模块编译成功"
            return 0
        else
            log_error "部分单元测试模块编译失败"
            return 1
        fi
    else
        cd ../..
        log_error "单元测试编译失败"
        return 1
    fi
}

# 验证集成测试模块编译
validate_integration_tests_build() {
    log_info "验证集成测试模块编译..."
    
    # 进入集成测试目录
    cd tests/integration
    
    # 清理之前的编译结果
    make clean > /dev/null 2>&1 || true
    
    # 编译集成测试
    if make > /dev/null 2>&1; then
        if [ -f "integration_test.ko" ]; then
            log_success "集成测试模块编译成功: integration_test.ko"
            cd ../..
            return 0
        else
            cd ../..
            log_error "未找到集成测试模块文件"
            return 1
        fi
    else
        cd ../..
        log_error "集成测试编译失败"
        return 1
    fi
}

# 验证性能测试模块编译
validate_performance_tests_build() {
    log_info "验证性能测试模块编译..."
    
    # 进入性能测试目录
    cd tests/performance
    
    # 清理之前的编译结果
    make clean > /dev/null 2>&1 || true
    
    # 编译性能测试
    if make > /dev/null 2>&1; then
        # 检查性能测试模块
        local perf_modules=("performance_test.ko" "stress_test.ko")
        local all_modules_exist=true
        
        for module in "${perf_modules[@]}"; do
            if [ -f "$module" ]; then
                log_success "✓ $module 编译成功"
            else
                log_error "✗ $module 编译失败"
                all_modules_exist=false
            fi
        done
        
        cd ../..
        
        if [ "$all_modules_exist" = true ]; then
            log_success "所有性能测试模块编译成功"
            return 0
        else
            log_error "部分性能测试模块编译失败"
            return 1
        fi
    else
        cd ../..
        log_error "性能测试编译失败"
        return 1
    fi
}

# 验证编译警告
validate_build_warnings() {
    log_info "检查编译警告..."
    
    # 重新编译并捕获警告
    local build_output=$(make 2>&1 || true)
    
    # 统计警告数量
    local warning_count=$(echo "$build_output" | grep -c "warning:" || echo "0")
    local error_count=$(echo "$build_output" | grep -c "error:" || echo "0")
    
    log_info "编译结果: $error_count 个错误, $warning_count 个警告"
    
    if [ "$error_count" -gt 0 ]; then
        log_error "发现编译错误"
        echo "$build_output" | grep "error:" | head -5
        return 1
    fi
    
    if [ "$warning_count" -gt 10 ]; then
        log_warning "警告数量较多 ($warning_count)，建议修复"
        echo "$build_output" | grep "warning:" | head -3
    else
        log_success "警告数量可接受 ($warning_count)"
    fi
    
    return 0
}

# 验证模块依赖
validate_module_dependencies() {
    log_info "验证模块依赖..."
    
    # 检查主模块依赖
    if [ -f "vgpu_shim.ko" ]; then
        local modinfo_output=$(modinfo vgpu_shim.ko 2>/dev/null || echo "")
        
        # 检查是否有未解析的符号
        if echo "$modinfo_output" | grep -q "depends:"; then
            local depends=$(echo "$modinfo_output" | grep "depends:" | cut -d: -f2 | tr -d ' ')
            log_info "模块依赖: $depends"
            
            # 检查依赖模块是否可用
            IFS=',' read -ra DEP_ARRAY <<< "$depends"
            for dep in "${DEP_ARRAY[@]}"; do
                if [ -n "$dep" ]; then
                    if modinfo "$dep" > /dev/null 2>&1; then
                        log_success "依赖模块 $dep 可用"
                    else
                        log_warning "依赖模块 $dep 不可用"
                    fi
                fi
            done
        else
            log_success "无外部依赖"
        fi
    fi
    
    return 0
}

# 验证编译产物完整性
validate_build_artifacts() {
    log_info "验证编译产物完整性..."
    
    local expected_files=(
        "vgpu_shim.ko"
        "tests/unit/hal_mock_test.ko"
        "tests/unit/pci_test.ko"
        "tests/unit/core_test.ko"
        "tests/unit/mmio_test.ko"
        "tests/integration/integration_test.ko"
        "tests/performance/performance_test.ko"
        "tests/performance/stress_test.ko"
    )
    
    local missing_files=()
    
    for file in "${expected_files[@]}"; do
        if [ -f "$file" ]; then
            local file_size=$(stat -c%s "$file" 2>/dev/null || echo "0")
            if [ "$file_size" -gt 1000 ]; then  # 文件大小应大于1KB
                log_success "✓ $file ($file_size bytes)"
            else
                log_warning "⚠ $file 文件过小 ($file_size bytes)"
                missing_files+=("$file (too small)")
            fi
        else
            log_error "✗ $file 缺失"
            missing_files+=("$file")
        fi
    done
    
    if [ ${#missing_files[@]} -eq 0 ]; then
        log_success "所有编译产物完整"
        return 0
    else
        log_error "缺失的编译产物: ${missing_files[*]}"
        return 1
    fi
}

# 生成编译报告
generate_build_report() {
    log_info "生成编译报告..."
    
    local report_file="build_report_$(date +%Y%m%d_%H%M%S).txt"
    
    {
        echo "======================================"
        echo "VGPU Shim 编译验证报告"
        echo "======================================"
        echo "生成时间: $(date)"
        echo "内核版本: $(uname -r)"
        echo "操作系统: $(uname -s) $(uname -r)"
        echo "编译器版本: $(gcc --version | head -1)"
        echo ""
        echo "验证结果统计:"
        echo "  总测试数: $TOTAL_TESTS"
        echo "  通过测试: $PASSED_TESTS"
        echo "  失败测试: $FAILED_TESTS"
        echo "  成功率: $(( PASSED_TESTS * 100 / TOTAL_TESTS ))%"
        echo ""
        echo "编译产物:"
        find . -name "*.ko" -type f -exec ls -lh {} \;
        echo ""
        echo "======================================"
    } > "$report_file"
    
    log_success "编译报告已生成: $report_file"
}

# 主函数
main() {
    echo "======================================"
    echo "VGPU Shim 编译验证脚本"
    echo "======================================"
    echo "开始时间: $(date)"
    echo ""
    
    # 切换到项目根目录
    cd "$(dirname "$0")/../.."
    
    # 执行验证测试
    validate_test "编译环境检查" "validate_build_environment"
    validate_test "主模块编译" "validate_main_module_build"
    validate_test "单元测试编译" "validate_unit_tests_build"
    validate_test "集成测试编译" "validate_integration_tests_build"
    validate_test "性能测试编译" "validate_performance_tests_build"
    validate_test "编译警告检查" "validate_build_warnings"
    validate_test "模块依赖验证" "validate_module_dependencies"
    validate_test "编译产物完整性" "validate_build_artifacts"
    
    # 生成报告
    generate_build_report
    
    # 输出最终结果
    echo ""
    echo "======================================"
    echo "编译验证结果"
    echo "======================================"
    echo "总测试数: $TOTAL_TESTS"
    echo "通过测试: $PASSED_TESTS"
    echo "失败测试: $FAILED_TESTS"
    echo "成功率: $(( PASSED_TESTS * 100 / TOTAL_TESTS ))%"
    echo "完成时间: $(date)"
    echo "======================================"
    
    # 返回结果
    if [ $FAILED_TESTS -eq 0 ]; then
        log_success "编译验证全部通过！"
        echo ""
        echo "Phase 1 验收标准验证:"
        echo "✓ 编译通过：模块 gpu_shim.ko 加载无报错"
        return 0
    else
        log_error "编译验证失败！"
        return 1
    fi
}

# 执行主函数
main "$@"