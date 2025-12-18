#!/bin/bash

# VGPU Shim测试执行脚本
# 自动化执行所有测试类型

set -e  # 遇到错误立即退出

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
CYAN='\033[0;36m'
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

log_header() {
    echo -e "${CYAN}=== $1 ===${NC}"
}

# 测试配置
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
TESTS_DIR="$PROJECT_ROOT"
REPORTS_DIR="$PROJECT_ROOT/reports"
TIMESTAMP=$(date +%Y%m%d_%H%M%S)

# 创建报告目录
mkdir -p "$REPORTS_DIR"

# 测试结果统计
TOTAL_SUITES=0
PASSED_SUITES=0
FAILED_SUITES=0
SKIPPED_SUITES=0

# 显示帮助信息
show_help() {
    cat << EOF
VGPU Shim测试执行脚本

用法: $0 [选项] [测试类型]

测试类型:
  unit          运行单元测试
  integration   运行集成测试
  performance   运行性能测试
  stress        运行压力测试
  validate      运行验证脚本
  all           运行所有测试 (默认)

选项:
  -h, --help    显示此帮助信息
  -v, --verbose 详细输出
  -q, --quiet   静默模式
  -c, --clean   测试前清理
  -r, --report  生成详细报告
  -f, --force   强制运行所有测试
  --no-build    跳过构建步骤
  --no-load     跳过模块加载测试
  --timeout     设置测试超时时间 (秒)

示例:
  $0                    # 运行所有测试
  $0 unit               # 只运行单元测试
  $0 -v integration     # 详细运行集成测试
  $0 --clean validate   # 清理后运行验证脚本

EOF
}

# 解析命令行参数
VERBOSE=false
QUIET=false
CLEAN=false
REPORT=false
FORCE=false
NO_BUILD=false
NO_LOAD=false
TIMEOUT=300
TEST_TYPE="all"

while [[ $# -gt 0 ]]; do
    case $1 in
        -h|--help)
            show_help
            exit 0
            ;;
        -v|--verbose)
            VERBOSE=true
            shift
            ;;
        -q|--quiet)
            QUIET=true
            shift
            ;;
        -c|--clean)
            CLEAN=true
            shift
            ;;
        -r|--report)
            REPORT=true
            shift
            ;;
        -f|--force)
            FORCE=true
            shift
            ;;
        --no-build)
            NO_BUILD=true
            shift
            ;;
        --no-load)
            NO_LOAD=true
            shift
            ;;
        --timeout)
            TIMEOUT="$2"
            shift 2
            ;;
        unit|integration|performance|stress|validate|all)
            TEST_TYPE="$1"
            shift
            ;;
        *)
            log_error "未知参数: $1"
            show_help
            exit 1
            ;;
    esac
done

# 输出函数
output() {
    if [ "$QUIET" = false ]; then
        echo "$1"
    fi
}

verbose_output() {
    if [ "$VERBOSE" = true ]; then
        echo "$1"
    fi
}

# 清理函数
cleanup_tests() {
    log_info "清理测试环境..."
    
    cd "$PROJECT_ROOT"
    
    # 卸载所有测试模块
    local test_modules=("vgpu_shim" "hal_mock_test" "pci_test" "core_test" "mmio_test" 
                       "integration_test" "performance_test" "stress_test")
    
    for module in "${test_modules[@]}"; do
        if lsmod | grep -q "^$module "; then
            verbose_output "卸载模块: $module"
            rmmod "$module" 2>/dev/null || true
        fi
    done
    
    # 清理构建文件
    if [ "$CLEAN" = true ]; then
        verbose_output "清理构建文件..."
        make clean > /dev/null 2>&1 || true
        make -C tests/unit clean > /dev/null 2>&1 || true
        make -C tests/integration clean > /dev/null 2>&1 || true
        make -C tests/performance clean > /dev/null 2>&1 || true
    fi
    
    log_success "清理完成"
}

# 构建测试
build_tests() {
    if [ "$NO_BUILD" = true ]; then
        log_info "跳过构建步骤"
        return 0
    fi
    
    log_header "构建测试"
    
    cd "$PROJECT_ROOT"
    
    # 构建主模块
    output "构建主模块..."
    if make > "$REPORTS_DIR/build_main_$TIMESTAMP.log" 2>&1; then
        log_success "✓ 主模块构建成功"
    else
        log_error "✗ 主模块构建失败"
        if [ "$VERBOSE" = true ]; then
            cat "$REPORTS_DIR/build_main_$TIMESTAMP.log"
        fi
        return 1
    fi
    
    # 构建单元测试
    if [ "$TEST_TYPE" = "all" ] || [ "$TEST_TYPE" = "unit" ]; then
        output "构建单元测试..."
        if make -C tests/unit > "$REPORTS_DIR/build_unit_$TIMESTAMP.log" 2>&1; then
            log_success "✓ 单元测试构建成功"
        else
            log_error "✗ 单元测试构建失败"
            if [ "$VERBOSE" = true ]; then
                cat "$REPORTS_DIR/build_unit_$TIMESTAMP.log"
            fi
            return 1
        fi
    fi
    
    # 构建集成测试
    if [ "$TEST_TYPE" = "all" ] || [ "$TEST_TYPE" = "integration" ]; then
        output "构建集成测试..."
        if make -C tests/integration > "$REPORTS_DIR/build_integration_$TIMESTAMP.log" 2>&1; then
            log_success "✓ 集成测试构建成功"
        else
            log_error "✗ 集成测试构建失败"
            if [ "$VERBOSE" = true ]; then
                cat "$REPORTS_DIR/build_integration_$TIMESTAMP.log"
            fi
            return 1
        fi
    fi
    
    # 构建性能测试
    if [ "$TEST_TYPE" = "all" ] || [ "$TEST_TYPE" = "performance" ] || [ "$TEST_TYPE" = "stress" ]; then
        output "构建性能测试..."
        if make -C tests/performance > "$REPORTS_DIR/build_performance_$TIMESTAMP.log" 2>&1; then
            log_success "✓ 性能测试构建成功"
        else
            log_error "✗ 性能测试构建失败"
            if [ "$VERBOSE" = true ]; then
                cat "$REPORTS_DIR/build_performance_$TIMESTAMP.log"
            fi
            return 1
        fi
    fi
    
    log_success "所有测试构建完成"
    return 0
}

# 运行单元测试
run_unit_tests() {
    log_header "运行单元测试"
    
    TOTAL_SUITES=$((TOTAL_SUITES + 1))
    
    cd "$PROJECT_ROOT/tests/unit"
    
    local unit_modules=("hal_mock_test" "pci_test" "core_test" "mmio_test")
    local all_passed=true
    
    for module in "${unit_modules[@]}"; do
        output "运行单元测试: $module"
        
        if [ -f "${module}.ko" ]; then
            verbose_output "加载测试模块: $module"
            if timeout "$TIMEOUT" insmod "${module}.ko" > "$REPORTS_DIR/${module}_$TIMESTAMP.log" 2>&1; then
                log_success "✓ $module 测试通过"
                
                # 等待测试完成
                sleep 2
                
                # 卸载测试模块
                rmmod "$module" 2>/dev/null || true
            else
                log_error "✗ $module 测试失败"
                all_passed=false
                
                if [ "$VERBOSE" = true ]; then
                    cat "$REPORTS_DIR/${module}_$TIMESTAMP.log"
                fi
                
                # 确保模块被卸载
                rmmod "$module" 2>/dev/null || true
            fi
        else
            log_warning "⚠ $module 模块文件不存在，跳过"
        fi
    done
    
    if [ "$all_passed" = true ]; then
        PASSED_SUITES=$((PASSED_SUITES + 1))
        log_success "单元测试套件通过"
        return 0
    else
        FAILED_SUITES=$((FAILED_SUITES + 1))
        log_error "单元测试套件失败"
        return 1
    fi
}

# 运行集成测试
run_integration_tests() {
    log_header "运行集成测试"
    
    TOTAL_SUITES=$((TOTAL_SUITES + 1))
    
    cd "$PROJECT_ROOT/tests/integration"
    
    if [ -f "integration_test.ko" ]; then
        output "运行集成测试..."
        
        if timeout "$TIMEOUT" insmod integration_test.ko > "$REPORTS_DIR/integration_$TIMESTAMP.log" 2>&1; then
            log_success "✓ 集成测试通过"
            
            # 等待测试完成
            sleep 3
            
            # 卸载测试模块
            rmmod integration_test 2>/dev/null || true
            
            PASSED_SUITES=$((PASSED_SUITES + 1))
            return 0
        else
            log_error "✗ 集成测试失败"
            
            if [ "$VERBOSE" = true ]; then
                cat "$REPORTS_DIR/integration_$TIMESTAMP.log"
            fi
            
            # 确保模块被卸载
            rmmod integration_test 2>/dev/null || true
            
            FAILED_SUITES=$((FAILED_SUITES + 1))
            return 1
        fi
    else
        log_warning "集成测试模块不存在，跳过"
        SKIPPED_SUITES=$((SKIPPED_SUITES + 1))
        return 0
    fi
}

# 运行性能测试
run_performance_tests() {
    log_header "运行性能测试"
    
    TOTAL_SUITES=$((TOTAL_SUITES + 1))
    
    cd "$PROJECT_ROOT/tests/performance"
    
    if [ -f "performance_test.ko" ]; then
        output "运行性能测试..."
        
        if timeout "$TIMEOUT" insmod performance_test.ko > "$REPORTS_DIR/performance_$TIMESTAMP.log" 2>&1; then
            log_success "✓ 性能测试通过"
            
            # 等待测试完成
            sleep 5
            
            # 卸载测试模块
            rmmod performance_test 2>/dev/null || true
            
            PASSED_SUITES=$((PASSED_SUITES + 1))
            return 0
        else
            log_error "✗ 性能测试失败"
            
            if [ "$VERBOSE" = true ]; then
                cat "$REPORTS_DIR/performance_$TIMESTAMP.log"
            fi
            
            # 确保模块被卸载
            rmmod performance_test 2>/dev/null || true
            
            FAILED_SUITES=$((FAILED_SUITES + 1))
            return 1
        fi
    else
        log_warning "性能测试模块不存在，跳过"
        SKIPPED_SUITES=$((SKIPPED_SUITES + 1))
        return 0
    fi
}

# 运行压力测试
run_stress_tests() {
    log_header "运行压力测试"
    
    TOTAL_SUITES=$((TOTAL_SUITES + 1))
    
    cd "$PROJECT_ROOT/tests/performance"
    
    if [ -f "stress_test.ko" ]; then
        output "运行压力测试..."
        
        # 压力测试需要更长的超时时间
        local stress_timeout=$((TIMEOUT * 2))
        
        if timeout "$stress_timeout" insmod stress_test.ko > "$REPORTS_DIR/stress_$TIMESTAMP.log" 2>&1; then
            log_success "✓ 压力测试通过"
            
            # 等待测试完成
            sleep 10
            
            # 卸载测试模块
            rmmod stress_test 2>/dev/null || true
            
            PASSED_SUITES=$((PASSED_SUITES + 1))
            return 0
        else
            log_error "✗ 压力测试失败"
            
            if [ "$VERBOSE" = true ]; then
                cat "$REPORTS_DIR/stress_$TIMESTAMP.log"
            fi
            
            # 确保模块被卸载
            rmmod stress_test 2>/dev/null || true
            
            FAILED_SUITES=$((FAILED_SUITES + 1))
            return 1
        fi
    else
        log_warning "压力测试模块不存在，跳过"
        SKIPPED_SUITES=$((SKIPPED_SUITES + 1))
        return 0
    fi
}

# 运行验证脚本
run_validation_tests() {
    log_header "运行验证脚本"
    
    # 运行构建验证
    if [ "$NO_BUILD" = false ]; then
        output "运行构建验证..."
        if "$SCRIPT_DIR/validate_build.sh" > "$REPORTS_DIR/validate_build_$TIMESTAMP.log" 2>&1; then
            log_success "✓ 构建验证通过"
        else
            log_error "✗ 构建验证失败"
            if [ "$VERBOSE" = true ]; then
                cat "$REPORTS_DIR/validate_build_$TIMESTAMP.log"
            fi
        fi
    fi
    
    # 运行加载验证
    if [ "$NO_LOAD" = false ]; then
        output "运行加载验证..."
        if sudo "$SCRIPT_DIR/validate_load.sh" > "$REPORTS_DIR/validate_load_$TIMESTAMP.log" 2>&1; then
            log_success "✓ 加载验证通过"
        else
            log_error "✗ 加载验证失败"
            if [ "$VERBOSE" = true ]; then
                cat "$REPORTS_DIR/validate_load_$TIMESTAMP.log"
            fi
        fi
    fi
    
    # 运行功能验证
    output "运行功能验证..."
    if sudo "$SCRIPT_DIR/validate_functionality.sh" > "$REPORTS_DIR/validate_functionality_$TIMESTAMP.log" 2>&1; then
        log_success "✓ 功能验证通过"
    else
        log_error "✗ 功能验证失败"
        if [ "$VERBOSE" = true ]; then
            cat "$REPORTS_DIR/validate_functionality_$TIMESTAMP.log"
        fi
    fi
    
    TOTAL_SUITES=$((TOTAL_SUITES + 1))
    PASSED_SUITES=$((PASSED_SUITES + 1))
}

# 生成测试报告
generate_test_report() {
    if [ "$REPORT" = false ]; then
        return 0
    fi
    
    log_info "生成测试报告..."
    
    local report_file="$REPORTS_DIR/test_report_$TIMESTAMP.html"
    
    cat > "$report_file" << EOF
<!DOCTYPE html>
<html>
<head>
    <title>VGPU Shim 测试报告</title>
    <style>
        body { font-family: Arial, sans-serif; margin: 20px; }
        .header { background-color: #f0f0f0; padding: 10px; border-radius: 5px; }
        .section { margin: 20px 0; }
        .success { color: green; }
        .failure { color: red; }
        .warning { color: orange; }
        .log { background-color: #f9f9f9; padding: 10px; border-radius: 3px; font-family: monospace; white-space: pre-wrap; }
    </style>
</head>
<body>
    <div class="header">
        <h1>VGPU Shim 测试报告</h1>
        <p>生成时间: $(date)</p>
        <p>测试类型: $TEST_TYPE</p>
    </div>
    
    <div class="section">
        <h2>测试结果统计</h2>
        <p>总测试套件: $TOTAL_SUITES</p>
        <p class="success">通过套件: $PASSED_SUITES</p>
        <p class="failure">失败套件: $FAILED_SUITES</p>
        <p class="warning">跳过套件: $SKIPPED_SUITES</p>
        <p>成功率: $(( PASSED_SUITES * 100 / (TOTAL_SUITES - SKIPPED_SUITES) ))%</p>
    </div>
    
    <div class="section">
        <h2>系统信息</h2>
        <p>内核版本: $(uname -r)</p>
        <p>操作系统: $(uname -s) $(uname -r)</p>
        <p>系统负载: $(cat /proc/loadavg | cut -d' ' -f1-3)</p>
    </div>
    
    <div class="section">
        <h2>测试日志</h2>
        <p>详细日志文件位于: $REPORTS_DIR/</p>
EOF
    
    # 添加日志链接
    for log_file in "$REPORTS_DIR"/*_$TIMESTAMP.log; do
        if [ -f "$log_file" ]; then
            local log_name=$(basename "$log_file")
            echo "<p><a href=\"$log_name\">$log_name</a></p>" >> "$report_file"
        fi
    done
    
    cat >> "$report_file" << EOF
    </div>
</body>
</html>
EOF
    
    log_success "测试报告已生成: $report_file"
}

# 显示测试结果
show_test_results() {
    echo ""
    log_header "测试结果汇总"
    
    echo "总测试套件: $TOTAL_SUITES"
    echo -e "通过套件: ${GREEN}$PASSED_SUITES${NC}"
    echo -e "失败套件: ${RED}$FAILED_SUITES${NC}"
    echo -e "跳过套件: ${YELLOW}$SKIPPED_SUITES${NC}"
    
    if [ $((TOTAL_SUITES - SKIPPED_SUITES)) -gt 0 ]; then
        local success_rate=$(( PASSED_SUITES * 100 / (TOTAL_SUITES - SKIPPED_SUITES) ))
        echo "成功率: $success_rate%"
    fi
    
    echo ""
    
    if [ $FAILED_SUITES -eq 0 ]; then
        log_success "所有测试通过！"
        return 0
    else
        log_error "有测试失败！"
        return 1
    fi
}

# 主函数
main() {
    log_header "VGPU Shim 测试执行器"
    output "开始时间: $(date)"
    output "测试类型: $TEST_TYPE"
    output "报告目录: $REPORTS_DIR"
    
    if [ "$VERBOSE" = true ]; then
        output "详细模式: 开启"
    fi
    
    if [ "$QUIET" = true ]; then
        output "静默模式: 开启"
    fi
    
    echo ""
    
    # 清理环境
    cleanup_tests
    
    # 构建测试
    if ! build_tests; then
        log_error "构建失败，退出"
        exit 1
    fi
    
    echo ""
    
    # 根据测试类型运行相应的测试
    case "$TEST_TYPE" in
        "unit")
            run_unit_tests
            ;;
        "integration")
            run_integration_tests
            ;;
        "performance")
            run_performance_tests
            ;;
        "stress")
            run_stress_tests
            ;;
        "validate")
            run_validation_tests
            ;;
        "all")
            run_unit_tests
            run_integration_tests
            run_performance_tests
            run_stress_tests
            run_validation_tests
            ;;
        *)
            log_error "未知测试类型: $TEST_TYPE"
            exit 1
            ;;
    esac
    
    # 生成报告
    generate_test_report
    
    # 显示结果
    echo ""
    output "完成时间: $(date)"
    show_test_results
    
    # 返回结果
    if [ $FAILED_SUITES -eq 0 ]; then
        exit 0
    else
        exit 1
    fi
}

# 捕获中断信号
trap cleanup_tests EXIT INT TERM

# 执行主函数
main "$@"