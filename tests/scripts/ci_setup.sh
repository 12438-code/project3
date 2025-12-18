#!/bin/bash

# VGPU Shim CI环境设置脚本
# 为持续集成环境准备必要的配置和依赖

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

# 检测CI环境
detect_ci_environment() {
    log_info "检测CI环境..."
    
    if [ -n "$CI" ]; then
        log_info "检测到通用CI环境"
        export CI_TYPE="generic"
    elif [ -n "$JENKINS_URL" ]; then
        log_info "检测到Jenkins环境"
        export CI_TYPE="jenkins"
    elif [ -n "$GITLAB_CI" ]; then
        log_info "检测到GitLab CI环境"
        export CI_TYPE="gitlab"
    elif [ -n "$GITHUB_ACTIONS" ]; then
        log_info "检测到GitHub Actions环境"
        export CI_TYPE="github"
    elif [ -n "$TRAVIS" ]; then
        log_info "检测到Travis CI环境"
        export CI_TYPE="travis"
    else
        log_warning "未检测到CI环境，使用本地配置"
        export CI_TYPE="local"
    fi
    
    log_success "CI类型: $CI_TYPE"
}

# 设置环境变量
setup_environment() {
    log_info "设置环境变量..."
    
    # 基本环境变量
    export PROJECT_NAME="vgpu_shim"
    export BUILD_DIR="$PWD/build"
    export TEST_DIR="$PWD/tests"
    export REPORT_DIR="$PWD/reports"
    export COVERAGE_DIR="$PWD/coverage"
    
    # 创建必要目录
    mkdir -p "$BUILD_DIR"
    mkdir -p "$REPORT_DIR"
    mkdir -p "$COVERAGE_DIR"
    
    # CI特定环境变量
    case "$CI_TYPE" in
        "github")
            export CI_BUILD_NUMBER="$GITHUB_RUN_NUMBER"
            export CI_BRANCH="$GITHUB_REF_NAME"
            export CI_COMMIT="$GITHUB_SHA"
            export CI_JOB_ID="$GITHUB_JOB"
            ;;
        "gitlab")
            export CI_BUILD_NUMBER="$CI_JOB_ID"
            export CI_BRANCH="$CI_COMMIT_REF_NAME"
            export CI_COMMIT="$CI_COMMIT_SHA"
            export CI_JOB_ID="$CI_JOB_ID"
            ;;
        "jenkins")
            export CI_BUILD_NUMBER="$BUILD_NUMBER"
            export CI_BRANCH="$GIT_BRANCH"
            export CI_COMMIT="$GIT_COMMIT"
            export CI_JOB_ID="$JOB_NAME"
            ;;
        "travis")
            export CI_BUILD_NUMBER="$TRAVIS_BUILD_NUMBER"
            export CI_BRANCH="$TRAVIS_BRANCH"
            export CI_COMMIT="$TRAVIS_COMMIT"
            export CI_JOB_ID="$TRAVIS_JOB_ID"
            ;;
        *)
            # 本地环境使用默认值
            export CI_BUILD_NUMBER="local"
            export CI_BRANCH="local"
            export CI_COMMIT="local"
            export CI_JOB_ID="local"
            ;;
    esac
    
    log_success "环境变量设置完成"
}

# 安装系统依赖
install_system_dependencies() {
    log_info "安装系统依赖..."
    
    # 检测包管理器
    if command -v apt-get > /dev/null 2>&1; then
        PACKAGE_MANAGER="apt"
    elif command -v yum > /dev/null 2>&1; then
        PACKAGE_MANAGER="yum"
    elif command -v dnf > /dev/null 2>&1; then
        PACKAGE_MANAGER="dnf"
    else
        log_error "未知的包管理器"
        return 1
    fi
    
    log_info "使用包管理器: $PACKAGE_MANAGER"
    
    case "$PACKAGE_MANAGER" in
        "apt")
            # 更新包列表
            sudo apt-get update -qq
            
            # 安装基本构建工具
            sudo apt-get install -y \
                build-essential \
                linux-headers-$(uname -r) \
                gcc \
                make \
                bc \
                curl \
                wget \
                git \
                python3 \
                python3-pip \
                jq \
                tree
            
            # 安装测试工具
            sudo apt-get install -y \
                gcov \
                lcov \
                genhtml \
                valgrind \
                kmod \
                pciutils
            
            # 安装覆盖率工具（如果需要）
            sudo apt-get install -y \
                python3-pytest \
                python3-coverage \
                lcov
            ;;
        "yum")
            # 安装EPEL仓库
            sudo yum install -y epel-release
            
            # 安装基本构建工具
            sudo yum groupinstall -y "Development Tools"
            sudo yum install -y \
                kernel-devel-$(uname -r) \
                gcc \
                make \
                bc \
                curl \
                wget \
                git \
                python3 \
                python3-pip \
                jq \
                tree
            
            # 安装测试工具
            sudo yum install -y \
                gcov \
                lcov \
                valgrind \
                kmod \
                pciutils
            
            # 安装覆盖率工具
            sudo yum install -y \
                python3-pytest \
                python3-coverage
            ;;
        "dnf")
            # 安装基本构建工具
            sudo dnf groupinstall -y "Development Tools"
            sudo dnf install -y \
                kernel-devel-$(uname -r) \
                gcc \
                make \
                bc \
                curl \
                wget \
                git \
                python3 \
                python3-pip \
                jq \
                tree
            
            # 安装测试工具
            sudo dnf install -y \
                gcov \
                lcov \
                valgrind \
                kmod \
                pciutils
            
            # 安装覆盖率工具
            sudo dnf install -y \
                python3-pytest \
                python3-coverage
            ;;
    esac
    
    log_success "系统依赖安装完成"
}

# 安装Python依赖
install_python_dependencies() {
    log_info "安装Python依赖..."
    
    # 升级pip
    python3 -m pip install --upgrade pip
    
    # 安装基本Python包
    python3 -m pip install \
        pytest \
        pytest-cov \
        pytest-html \
        pytest-xdist \
        coverage \
        requests \
        jinja2 \
        pyyaml \
        jsonschema
    
    log_success "Python依赖安装完成"
}

# 配置内核模块签名
setup_module_signing() {
    log_info "配置内核模块签名..."
    
    # 检查是否需要签名
    if [ -f "/sys/module/signature" ]; then
        log_info "检测到内核模块签名要求"
        
        # 生成测试密钥（如果不存在）
        if [ ! -f "$BUILD_DIR/test_key.priv" ]; then
            log_info "生成测试签名密钥..."
            mkdir -p "$BUILD_DIR"
            
            # 生成私钥
            openssl genrsa -out "$BUILD_DIR/test_key.priv" 2048
            
            # 生成公钥
            openssl rsa -in "$BUILD_DIR/test_key.priv" -pubout -out "$BUILD_DIR/test_key.pub"
            
            # 生成x509证书
            openssl req -new -x509 -key "$BUILD_DIR/test_key.priv" -out "$BUILD_DIR/test_key.x509" -days 365 -subj "/CN=Test Key"
            
            log_success "测试签名密钥生成完成"
        fi
        
        # 设置签名环境变量
        export MODULE_SIGN_KEY="$BUILD_DIR/test_key.priv"
        export MODULE_SIGN_CERT="$BUILD_DIR/test_key.x509"
        
        log_success "模块签名配置完成"
    else
        log_info "内核模块签名不是必需的"
    fi
}

# 配置测试环境
setup_test_environment() {
    log_info "配置测试环境..."
    
    # 设置内核参数
    echo 8 > /proc/sys/kernel/printk 2>/dev/null || true
    echo 1 > /proc/sys/kernel/sysrq 2>/dev/null || true
    
    # 加载必要的内核模块
    sudo modprobe vfio 2>/dev/null || true
    sudo modprobe vfio-pci 2>/dev/null || true
    sudo modprobe vfio-iommu 2>/dev/null || true
    
    # 设置权限
    sudo chmod 666 /dev/kmsg 2>/dev/null || true
    sudo chmod 666 /proc/kmsg 2>/dev/null || true
    
    log_success "测试环境配置完成"
}

# 配置覆盖率环境
setup_coverage_environment() {
    log_info "配置覆盖率环境..."
    
    # 设置覆盖率编译标志
    export CFLAGS="--coverage -g -O0"
    export ccflags-y="$CFLAGS -I$(PWD)/include"
    
    # 设置覆盖率工具
    export GCOV_PREFIX="$COVERAGE_DIR"
    export LCOV_OPTS="--rc lcov_branch_coverage=1"
    
    log_success "覆盖率环境配置完成"
}

# 配置性能测试环境
setup_performance_environment() {
    log_info "配置性能测试环境..."
    
    # 设置性能测试参数
    export PERF_TEST_ITERATIONS=${PERF_TEST_ITERATIONS:-10000}
    export PERF_TEST_TIMEOUT=${PERF_TEST_TIMEOUT:-300}
    export PERF_TEST_THREADS=${PERF_TEST_THREADS:-4}
    
    # 设置性能监控
    export PERF_RECORD=${PERF_RECORD:-true}
    export PERF_STAT=${PERF_STAT:-true}
    
    log_success "性能测试环境配置完成"
}

# 配置报告环境
setup_reporting_environment() {
    log_info "配置报告环境..."
    
    # 设置报告格式
    export REPORT_FORMAT=${REPORT_FORMAT:-html}
    export REPORT_INCLUDE_COVERAGE=${REPORT_INCLUDE_COVERAGE:-true}
    export REPORT_INCLUDE_PERFORMANCE=${REPORT_INCLUDE_PERFORMANCE:-true}
    
    # 设置报告上传
    export REPORT_UPLOAD_URL=${REPORT_UPLOAD_URL:-}
    export REPORT_UPLOAD_TOKEN=${REPORT_UPLOAD_TOKEN:-}
    
    log_success "报告环境配置完成"
}

# 验证环境
validate_environment() {
    log_info "验证环境..."
    
    # 检查基本工具
    local tools=("gcc" "make" "git" "python3")
    for tool in "${tools[@]}"; do
        if command -v "$tool" > /dev/null 2>&1; then
            log_success "✓ $tool 可用"
        else
            log_error "✗ $tool 不可用"
            return 1
        fi
    done
    
    # 检查内核头文件
    if [ -d "/lib/modules/$(uname -r)/build" ]; then
        log_success "✓ 内核头文件可用"
    else
        log_error "✗ 内核头文件不可用"
        return 1
    fi
    
    # 检查测试权限
    if [ "$(id -u)" -eq 0 ]; then
        log_success "✓ 具有root权限"
    else
        log_warning "⚠ 不具有root权限，某些测试可能失败"
    fi
    
    log_success "环境验证完成"
}

# 显示环境信息
show_environment_info() {
    log_info "环境信息:"
    echo "  CI类型: $CI_TYPE"
    echo "  构建号: $CI_BUILD_NUMBER"
    echo "  分支: $CI_BRANCH"
    echo "  提交: $CI_COMMIT"
    echo "  作业ID: $CI_JOB_ID"
    echo "  内核版本: $(uname -r)"
    echo "  架构: $(uname -m)"
    echo "  编译器: $(gcc --version | head -1)"
    echo "  Python版本: $(python3 --version)"
    echo "  工作目录: $PWD"
    echo "  构建目录: $BUILD_DIR"
    echo "  测试目录: $TEST_DIR"
    echo "  报告目录: $REPORT_DIR"
    echo "  覆盖率目录: $COVERAGE_DIR"
}

# 显示帮助信息
show_help() {
    cat << EOF
VGPU Shim CI环境设置脚本

用法: $0 [选项]

选项:
  -h, --help      显示此帮助信息
  -v, --verbose   详细输出
  -q, --quiet     静默模式
  --no-deps      跳过依赖安装
  --no-sign      跳过模块签名配置
  --no-perf      跳过性能测试配置
  --no-coverage  跳过覆盖率配置

环境变量:
  CI_BUILD_NUMBER        构建号
  CI_BRANCH             分支名
  CI_COMMIT             提交哈希
  CI_JOB_ID             作业ID
  PERF_TEST_ITERATIONS   性能测试迭代次数
  PERF_TEST_TIMEOUT      性能测试超时时间
  PERF_TEST_THREADS      性能测试线程数
  REPORT_FORMAT         报告格式 (html, json, xml)
  REPORT_UPLOAD_URL      报告上传URL
  REPORT_UPLOAD_TOKEN    报告上传令牌

示例:
  $0                           # 标准设置
  $0 --verbose                 # 详细输出
  $0 --no-deps                 # 跳过依赖安装
  $0 --no-coverage             # 跳过覆盖率配置

EOF
}

# 主函数
main() {
    echo "======================================"
    echo "VGPU Shim CI环境设置"
    echo "======================================"
    echo "开始时间: $(date)"
    echo ""
    
    # 解析命令行参数
    VERBOSE=false
    QUIET=false
    NO_DEPS=false
    NO_SIGN=false
    NO_PERF=false
    NO_COVERAGE=false
    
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
            --no-deps)
                NO_DEPS=true
                shift
                ;;
            --no-sign)
                NO_SIGN=true
                shift
                ;;
            --no-perf)
                NO_PERF=true
                shift
                ;;
            --no-coverage)
                NO_COVERAGE=true
                shift
                ;;
            *)
                log_error "未知参数: $1"
                show_help
                exit 1
                ;;
        esac
    done
    
    # 设置详细输出
    if [ "$VERBOSE" = true ]; then
        set -x
    fi
    
    # 执行设置步骤
    detect_ci_environment
    setup_environment
    
    if [ "$NO_DEPS" = false ]; then
        install_system_dependencies
        install_python_dependencies
    fi
    
    if [ "$NO_SIGN" = false ]; then
        setup_module_signing
    fi
    
    setup_test_environment
    
    if [ "$NO_COVERAGE" = false ]; then
        setup_coverage_environment
    fi
    
    if [ "$NO_PERF" = false ]; then
        setup_performance_environment
    fi
    
    setup_reporting_environment
    validate_environment
    show_environment_info
    
    echo ""
    echo "======================================"
    echo "CI环境设置完成"
    echo "完成时间: $(date)"
    echo "======================================"
}

# 执行主函数
main "$@"