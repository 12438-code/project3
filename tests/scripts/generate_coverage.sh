#!/bin/bash

# VGPU Shim测试覆盖率生成脚本
# 生成测试覆盖率报告和自动化支持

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

# 配置
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
COVERAGE_DIR="$PROJECT_ROOT/coverage"
REPORTS_DIR="$PROJECT_ROOT/reports"
TIMESTAMP=$(date +%Y%m%d_%H%M%S)

# 创建目录
mkdir -p "$COVERAGE_DIR"
mkdir -p "$REPORTS_DIR"

# 覆盖率工具检查
check_coverage_tools() {
    log_info "检查覆盖率工具..."
    
    # 检查gcov
    if ! command -v gcov > /dev/null 2>&1; then
        log_warning "gcov未安装，尝试安装..."
        if command -v apt-get > /dev/null 2>&1; then
            sudo apt-get update && sudo apt-get install -y gcov
        elif command -v yum > /dev/null 2>&1; then
            sudo yum install -y gcov
        else
            log_error "无法自动安装gcov，请手动安装"
            return 1
        fi
    fi
    
    # 检查lcov
    if ! command -v lcov > /dev/null 2>&1; then
        log_warning "lcov未安装，尝试安装..."
        if command -v apt-get > /dev/null 2>&1; then
            sudo apt-get update && sudo apt-get install -y lcov
        elif command -v yum > /dev/null 2>&1; then
            sudo yum install -y lcov
        else
            log_error "无法自动安装lcov，请手动安装"
            return 1
        fi
    fi
    
    # 检查genhtml
    if ! command -v genhtml > /dev/null 2>&1; then
        log_warning "genhtml未安装，尝试安装..."
        if command -v apt-get > /dev/null 2>&1; then
            sudo apt-get update && sudo apt-get install -y lcov
        elif command -v yum > /dev/null 2>&1; then
            sudo yum install -y lcov
        else
            log_error "无法自动安装genhtml，请手动安装"
            return 1
        fi
    fi
    
    log_success "覆盖率工具检查完成"
    return 0
}

# 清理覆盖率数据
clean_coverage() {
    log_info "清理覆盖率数据..."
    
    cd "$PROJECT_ROOT"
    
    # 清理之前的覆盖率数据
    find . -name "*.gcda" -delete 2>/dev/null || true
    find . -name "*.gcno" -delete 2>/dev/null || true
    find . -name "*.gcov" -delete 2>/dev/null || true
    rm -rf "$COVERAGE_DIR"/* 2>/dev/null || true
    
    log_success "覆盖率数据清理完成"
}

# 编译带覆盖率的代码
build_with_coverage() {
    log_info "编译带覆盖率的代码..."
    
    cd "$PROJECT_ROOT"
    
    # 清理之前的构建
    make clean > /dev/null 2>&1 || true
    
    # 设置覆盖率编译标志
    export CFLAGS="--coverage -g -O0"
    export ccflags-y="$CFLAGS -I$(PWD)/include"
    
    # 编译主模块
    if make > "$REPORTS_DIR/build_coverage_$TIMESTAMP.log" 2>&1; then
        log_success "主模块编译完成"
    else
        log_error "主模块编译失败"
        if [ "$VERBOSE" = true ]; then
            cat "$REPORTS_DIR/build_coverage_$TIMESTAMP.log"
        fi
        return 1
    fi
    
    # 编译测试模块
    if make -C tests/unit > "$REPORTS_DIR/build_tests_coverage_$TIMESTAMP.log" 2>&1; then
        log_success "测试模块编译完成"
    else
        log_error "测试模块编译失败"
        if [ "$VERBOSE" = true ]; then
            cat "$REPORTS_DIR/build_tests_coverage_$TIMESTAMP.log"
        fi
        return 1
    fi
    
    log_success "覆盖率编译完成"
}

# 运行覆盖率测试
run_coverage_tests() {
    log_info "运行覆盖率测试..."
    
    cd "$PROJECT_ROOT"
    
    # 创建覆盖率数据目录
    mkdir -p "$COVERAGE_DIR"
    
    # 运行单元测试
    log_info "运行单元测试..."
    if sudo insmod tests/unit/hal_mock_test.ko > /dev/null 2>&1; then
        sleep 2
        sudo rmmod hal_mock_test > /dev/null 2>&1 || true
    fi
    
    if sudo insmod tests/unit/pci_test.ko > /dev/null 2>&1; then
        sleep 2
        sudo rmmod pci_test > /dev/null 2>&1 || true
    fi
    
    if sudo insmod tests/unit/core_test.ko > /dev/null 2>&1; then
        sleep 2
        sudo rmmod core_test > /dev/null 2>&1 || true
    fi
    
    if sudo insmod tests/unit/mmio_test.ko > /dev/null 2>&1; then
        sleep 2
        sudo rmmod mmio_test > /dev/null 2>&1 || true
    fi
    
    # 运行集成测试
    log_info "运行集成测试..."
    if sudo insmod tests/integration/integration_test.ko > /dev/null 2>&1; then
        sleep 3
        sudo rmmod integration_test > /dev/null 2>&1 || true
    fi
    
    # 运行性能测试
    log_info "运行性能测试..."
    if sudo insmod tests/performance/performance_test.ko > /dev/null 2>&1; then
        sleep 5
        sudo rmmod performance_test > /dev/null 2>&1 || true
    fi
    
    log_success "覆盖率测试完成"
}

# 收集覆盖率数据
collect_coverage_data() {
    log_info "收集覆盖率数据..."
    
    cd "$PROJECT_ROOT"
    
    # 收集主模块覆盖率
    if [ -f "vgpu_shim.gcno" ]; then
        log_info "收集主模块覆盖率..."
        lcov --capture --directory . --output-file "$COVERAGE_DIR/main_coverage.info" > /dev/null 2>&1 || true
    fi
    
    # 收集测试模块覆盖率
    for test_dir in tests/unit tests/integration tests/performance; do
        if [ -d "$test_dir" ]; then
            cd "$test_dir"
            log_info "收集 $test_dir 覆盖率..."
            
            # 查找.gcda文件
            find . -name "*.gcda" -exec gcov {} \; > /dev/null 2>&1 || true
            
            # 生成lcov信息
            lcov --capture --directory . --output-file "$COVERAGE_DIR/$(basename $test_dir)_coverage.info" > /dev/null 2>&1 || true
            
            cd "$PROJECT_ROOT"
        fi
    done
    
    # 合并覆盖率数据
    log_info "合并覆盖率数据..."
    lcov --add-tracefile "$COVERAGE_DIR"/*.info --output-file "$COVERAGE_DIR/total_coverage.info" > /dev/null 2>&1 || true
    
    # 过滤系统文件
    lcov --remove "$COVERAGE_DIR/total_coverage.info" "/usr/*" --output-file "$COVERAGE_DIR/filtered_coverage.info" > /dev/null 2>&1 || true
    
    log_success "覆盖率数据收集完成"
}

# 生成覆盖率报告
generate_coverage_report() {
    log_info "生成覆盖率报告..."
    
    cd "$PROJECT_ROOT"
    
    # 生成HTML报告
    if [ -f "$COVERAGE_DIR/filtered_coverage.info" ]; then
        log_info "生成HTML覆盖率报告..."
        genhtml "$COVERAGE_DIR/filtered_coverage.info" --output-directory "$COVERAGE_DIR/html" --title "VGPU Shim Coverage Report" --legend --show-details > /dev/null 2>&1 || true
        
        if [ -d "$COVERAGE_DIR/html" ]; then
            log_success "HTML覆盖率报告生成完成: $COVERAGE_DIR/html/index.html"
        else
            log_warning "HTML报告生成失败"
        fi
    fi
    
    # 生成文本报告
    if [ -f "$COVERAGE_DIR/filtered_coverage.info" ]; then
        log_info "生成文本覆盖率报告..."
        lcov --summary "$COVERAGE_DIR/filtered_coverage.info" > "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt" 2>/dev/null || true
        
        # 生成详细报告
        lcov --list "$COVERAGE_DIR/filtered_coverage.info" > "$REPORTS_DIR/coverage_detail_$TIMESTAMP.txt" 2>/dev/null || true
        
        log_success "文本覆盖率报告生成完成"
    fi
    
    # 生成JSON报告
    if [ -f "$COVERAGE_DIR/filtered_coverage.info" ]; then
        log_info "生成JSON覆盖率报告..."
        
        # 创建JSON报告
        cat > "$REPORTS_DIR/coverage_$TIMESTAMP.json" << EOF
{
    "timestamp": "$(date -Iseconds)",
    "project": "VGPU Shim",
    "coverage_file": "$COVERAGE_DIR/filtered_coverage.info",
    "html_report": "$COVERAGE_DIR/html/index.html",
    "summary_file": "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt",
    "detail_file": "$REPORTS_DIR/coverage_detail_$TIMESTAMP.txt"
}
EOF
        
        log_success "JSON覆盖率报告生成完成"
    fi
}

# 分析覆盖率结果
analyze_coverage() {
    log_info "分析覆盖率结果..."
    
    if [ -f "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt" ]; then
        log_info "覆盖率摘要:"
        cat "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt"
        
        # 提取关键指标
        local total_lines=$(grep "lines......:" "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt" | awk '{print $2}' | sed 's/%//')
        local covered_lines=$(grep "lines......:" "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt" | awk '{print $3}' | sed 's/%//')
        
        if [ -n "$total_lines" ] && [ -n "$covered_lines" ]; then
            local coverage_percent=$(echo "scale=2; $covered_lines * 100 / $total_lines" | bc -l 2>/dev/null || echo "N/A")
            log_info "总体覆盖率: ${coverage_percent}%"
            
            # 覆盖率评估
            if (( $(echo "$coverage_percent >= 80" | bc -l 2>/dev/null || echo 0) )); then
                log_success "覆盖率良好 (>=80%)"
            elif (( $(echo "$coverage_percent >= 60" | bc -l 2>/dev/null || echo 0) )); then
                log_warning "覆盖率一般 (>=60%, <80%)"
            else
                log_error "覆盖率不足 (<60%)"
            fi
        fi
    fi
    
    # 显示未覆盖的文件
    if [ -f "$REPORTS_DIR/coverage_detail_$TIMESTAMP.txt" ]; then
        log_info "未覆盖的文件:"
        grep -E "0\.0%|1\.[0-9]%" "$REPORTS_DIR/coverage_detail_$TIMESTAMP.txt" | head -10 || true
    fi
}

# 生成覆盖率趋势报告
generate_coverage_trend() {
    log_info "生成覆盖率趋势报告..."
    
    local trend_file="$REPORTS_DIR/coverage_trend.csv"
    
    # 创建CSV文件头（如果不存在）
    if [ ! -f "$trend_file" ]; then
        echo "timestamp,total_lines,covered_lines,coverage_percent" > "$trend_file"
    fi
    
    # 提取当前覆盖率数据
    if [ -f "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt" ]; then
        local total_lines=$(grep "lines......:" "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt" | awk '{print $2}' | sed 's/%//')
        local covered_lines=$(grep "lines......:" "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt" | awk '{print $3}' | sed 's/%//')
        local coverage_percent=$(grep "lines......:" "$REPORTS_DIR/coverage_summary_$TIMESTAMP.txt" | awk '{print $4}' | sed 's/%//')
        
        # 添加到趋势文件
        echo "$TIMESTAMP,$total_lines,$covered_lines,$coverage_percent" >> "$trend_file"
        
        log_success "覆盖率趋势数据已更新"
    fi
}

# 上传覆盖率报告（可选）
upload_coverage() {
    if [ -n "$COVERAGE_UPLOAD_URL" ]; then
        log_info "上传覆盖率报告到: $COVERAGE_UPLOAD_URL"
        
        # 上传HTML报告
        if [ -d "$COVERAGE_DIR/html" ]; then
            cd "$COVERAGE_DIR"
            tar -czf "$REPORTS_DIR/coverage_html_$TIMESTAMP.tar.gz" html/
            
            # 使用curl上传（示例）
            if command -v curl > /dev/null 2>&1; then
                curl -X POST -F "file=@$REPORTS_DIR/coverage_html_$TIMESTAMP.tar.gz" \
                     -F "project=vgpu_shim" \
                     -F "timestamp=$TIMESTAMP" \
                     "$COVERAGE_UPLOAD_URL" || true
                log_success "覆盖率报告上传完成"
            else
                log_warning "curl未安装，跳过上传"
            fi
        fi
    else
        log_info "未设置覆盖率上传URL，跳过上传"
    fi
}

# 清理临时文件
cleanup_temp_files() {
    log_info "清理临时文件..."
    
    cd "$PROJECT_ROOT"
    
    # 清理编译生成的覆盖率文件
    find . -name "*.gcda" -delete 2>/dev/null || true
    find . -name "*.gcov" -delete 2>/dev/null || true
    
    # 保留.gcno文件用于下次编译
    
    log_success "临时文件清理完成"
}

# 显示帮助信息
show_help() {
    cat << EOF
VGPU Shim 覆盖率生成脚本

用法: $0 [选项]

选项:
  -h, --help      显示此帮助信息
  -v, --verbose   详细输出
  -q, --quiet     静默模式
  -c, --clean     清理覆盖率数据
  -b, --build     编译带覆盖率的代码
  -t, --test      运行覆盖率测试
  -r, --report     生成覆盖率报告
  -a, --analyze    分析覆盖率结果
  -u, --upload     上传覆盖率报告
  --trend         生成覆盖率趋势
  --all           执行完整覆盖率流程

环境变量:
  COVERAGE_UPLOAD_URL  覆盖率报告上传URL
  VERBOSE            详细输出模式

示例:
  $0 --all                    # 执行完整流程
  $0 --build --test --report  # 编译、测试、生成报告
  $0 --analyze                # 分析现有覆盖率数据

EOF
}

# 主函数
main() {
    echo "======================================"
    echo "VGPU Shim 覆盖率生成工具"
    echo "======================================"
    echo "开始时间: $(date)"
    echo ""
    
    # 解析命令行参数
    CLEAN=false
    BUILD=false
    TEST=false
    REPORT=false
    ANALYZE=false
    UPLOAD=false
    TREND=false
    ALL=false
    
    while [[ $# -gt 0 ]]; do
        case $1 in
            -h|--help)
                show_help
                exit 0
                ;;
            -v|--verbose)
                export VERBOSE=true
                shift
                ;;
            -q|--quiet)
                export QUIET=true
                shift
                ;;
            -c|--clean)
                CLEAN=true
                shift
                ;;
            -b|--build)
                BUILD=true
                shift
                ;;
            -t|--test)
                TEST=true
                shift
                ;;
            -r|--report)
                REPORT=true
                shift
                ;;
            -a|--analyze)
                ANALYZE=true
                shift
                ;;
            -u|--upload)
                UPLOAD=true
                shift
                ;;
            --trend)
                TREND=true
                shift
                ;;
            --all)
                ALL=true
                shift
                ;;
            *)
                log_error "未知参数: $1"
                show_help
                exit 1
                ;;
        esac
    done
    
    # 检查覆盖率工具
    check_coverage_tools
    
    # 执行相应操作
    if [ "$ALL" = true ]; then
        clean_coverage
        build_with_coverage
        run_coverage_tests
        collect_coverage_data
        generate_coverage_report
        analyze_coverage
        generate_coverage_trend
        upload_coverage
        cleanup_temp_files
    else
        if [ "$CLEAN" = true ]; then
            clean_coverage
        fi
        
        if [ "$BUILD" = true ]; then
            build_with_coverage
        fi
        
        if [ "$TEST" = true ]; then
            run_coverage_tests
        fi
        
        if [ "$REPORT" = true ]; then
            collect_coverage_data
            generate_coverage_report
        fi
        
        if [ "$ANALYZE" = true ]; then
            analyze_coverage
        fi
        
        if [ "$TREND" = true ]; then
            generate_coverage_trend
        fi
        
        if [ "$UPLOAD" = true ]; then
            upload_coverage
        fi
        
        if [ "$CLEAN" = false ] && [ "$BUILD" = false ] && [ "$TEST" = false ] && \
           [ "$REPORT" = false ] && [ "$ANALYZE" = false ] && [ "$UPLOAD" = false ] && [ "$TREND" = false ]; then
            log_warning "未指定任何操作，使用 --all 执行完整流程"
        fi
    fi
    
    echo ""
    echo "完成时间: $(date)"
    echo "======================================"
}

# 执行主函数
main "$@"