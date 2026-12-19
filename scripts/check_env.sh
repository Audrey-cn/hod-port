#!/usr/bin/env bash
# Check host dependencies for hod-port without installing or modifying anything.
# Usage: bash scripts/check_env.sh
# Exit status: 0 if all required checks pass, 1 if any required dependency is missing.

set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
fails=0

ok()   { printf '[ OK ] %s\n' "$*"; }
info() { printf '[INFO] %s\n' "$*"; }
warn() { printf '[WARN] %s\n' "$*"; }
fail() { printf '[FAIL] %s\n' "$*"; fails=$((fails + 1)); }
section() { printf '\n== %s ==\n' "$*"; }
have() { command -v "$1" >/dev/null 2>&1; }

section "基础命令"
for cmd in python3 clang++ javac keytool zip openssl; do
    if have "$cmd"; then
        ok "$cmd -> $(command -v "$cmd")"
    else
        fail "$cmd 未找到，请安装并放入 PATH"
    fi
done

if have shasum; then
    ok "shasum -> $(command -v shasum)"
elif have sha256sum; then
    if grep -q 'sha256sum' "$ROOT/build.sh" 2>/dev/null; then
        ok "sha256sum -> $(command -v sha256sum)（build.sh 会回退到 sha256sum）"
    else
        fail "shasum 未找到且 build.sh 未回退到 sha256sum；请安装 shasum/Digest::SHA"
    fi
else
    fail "shasum/sha256sum 均未找到；请安装 Perl Digest::SHA 或 coreutils"
fi

if have adb; then
    info "adb -> $(command -v adb)（仅真机测试需要）"
else
    info "未找到 adb（可选，仅真机部署/性能测试需要）"
fi

section "Python 与依赖"
if have python3; then
    if python3 -c 'import sys; raise SystemExit(0 if sys.version_info >= (3, 9) else 1)' >/dev/null 2>&1; then
        ok "Python $(python3 -c 'import sys; print(".".join(map(str, sys.version_info[:3])))')（要求 >= 3.9）"
    else
        fail "Python 版本过低，需要 3.9 或更高"
    fi

    if python3 -c 'import numpy' >/dev/null 2>&1; then
        ok "numpy $(python3 -c 'import numpy; print(numpy.__version__)')"
    else
        fail "缺少 numpy；执行：python3 -m pip install -r requirements.txt"
    fi

    if python3 -c 'import PIL' >/dev/null 2>&1; then
        ok "Pillow $(python3 -c 'import PIL; print(PIL.__version__)')"
    else
        fail "缺少 Pillow；执行：python3 -m pip install -r requirements.txt"
    fi

    for mod in unicorn elftools; do
        if python3 -c "import $mod" >/dev/null 2>&1; then
            ok "可选模块 $mod 已安装"
        else
            info "可选模块 $mod 未安装（仅离线差分/oracle 脚本需要；见 requirements-optional.txt）"
        fi
    done
fi

section "FFmpeg（import.sh 必需：XMA2 解码 + Vorbis 编码）"
ff=""
if [ -n "${FFMPEG:-}" ]; then
    if [ -x "$FFMPEG" ]; then
        ff="$FFMPEG"
        ok "FFMPEG=$ff"
    else
        fail "FFMPEG=\"$FFMPEG\" 不存在或不可执行"
    fi
elif have ffmpeg; then
    ff="$(command -v ffmpeg)"
    ok "ffmpeg -> $ff"
else
    fail "未找到 ffmpeg；安装 ffmpeg，或导出 FFMPEG=/absolute/path/to/ffmpeg"
fi

if [ -n "$ff" ]; then
    if "$ff" -hide_banner -decoders 2>/dev/null | grep -qi 'xma2'; then
        ok "ffmpeg 支持 xma2 解码"
    else
        fail "ffmpeg 缺少 xma2 解码器；请换用完整构建并设置 FFMPEG"
    fi
    if "$ff" -hide_banner -encoders 2>/dev/null | grep -qi 'libvorbis'; then
        ok "ffmpeg 支持 libvorbis 编码"
    elif "$ff" -hide_banner -encoders 2>/dev/null | grep -qi 'vorbis'; then
        warn "ffmpeg 仅有内置实验性 vorbis 编码器；建议使用带 libvorbis 的完整构建"
    else
        fail "ffmpeg 缺少 Vorbis 编码器（libvorbis 或 vorbis）"
    fi
fi

section "Android SDK / NDK（build.sh 必需）"
sdk="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
if [ -d "$sdk" ]; then
    ok "Android SDK -> $sdk"
else
    fail "Android SDK 未找到（$sdk）；请安装 SDK 并设置 ANDROID_HOME"
fi

if [ -f "$sdk/platforms/android-35/android.jar" ]; then
    ok "platforms/android-35/android.jar"
else
    fail "缺少 Android platform 35；sdkmanager \"platforms;android-35\""
fi

bt="$sdk/build-tools/36.0.0"
for tool in aapt2 d8 zipalign apksigner; do
    if [ -x "$bt/$tool" ]; then
        ok "build-tools/36.0.0/$tool"
    else
        fail "缺少可执行的 build-tools/36.0.0/$tool；sdkmanager \"build-tools;36.0.0\""
    fi
done

ndk="${ANDROID_NDK_HOME:-$sdk/ndk/28.2.13676358}"
host_os="$(uname -s | tr '[:upper:]' '[:lower:]')"
prebuilt="${NDK_PREBUILT:-$host_os-x86_64}"
bin="${BIN:-$ndk/toolchains/llvm/prebuilt/$prebuilt/bin}"
if [ -x "$bin/aarch64-linux-android28-clang++" ]; then
    ok "NDK 编译器 -> $bin/aarch64-linux-android28-clang++"
else
    fail "缺少 NDK 编译器（$bin/aarch64-linux-android28-clang++）；sdkmanager \"ndk;28.2.13676358\"，或设置 ANDROID_NDK_HOME / NDK_PREBUILT / BIN"
fi

section "HOD_SIGNING_DIR（可选）"
if [ -n "${HOD_SIGNING_DIR:-}" ]; then
    if [ -f "$HOD_SIGNING_DIR/native.jks" ] && [ -f "$HOD_SIGNING_DIR/key.pass" ]; then
        ok "HOD_SIGNING_DIR 包含 native.jks 与 key.pass"
    else
        fail "HOD_SIGNING_DIR 必须同时包含 native.jks 与 key.pass"
    fi
else
    info "未设置 HOD_SIGNING_DIR；build.sh 会在 private/ 下自动生成本地测试密钥（不要提交）"
fi

section "本地原版派生资源（BYOG，不随仓库分发）"
if [ -f "$ROOT/private/assets/stage00_00_set.dat" ]; then
    ok "$ROOT/private/assets 已导入"
else
    info "$ROOT/private/assets 尚未导入；拥有原版数据后运行 import.sh（见 docs/SETUP.md）"
fi

section "可选私有对照工具（不随仓库分发；普通构建/回归不需要）"
check_optional() {
    label="$1"; path="$2"
    if [ -e "$path" ]; then
        ok "$label 已提供"
    else
        info "$label 未提供（可选，仅部分差分/oracle 脚本需要）"
    fi
}
tools="${HOD_TOOLS:-$ROOT/private/tools}"
check_optional "REX_SDK" "${REX_SDK:-$tools/rex-sdk}"
check_optional "REX_GEN" "${REX_GEN:-$tools/rex-gen}"
check_optional "TU2_IMAGE" "${TU2_IMAGE:-$tools/tu2_image.bin}"
check_optional "STAGE_READER/LOCAL_STAGE_READER" "${LOCAL_STAGE_READER:-${STAGE_READER:-$tools/stage-test}}"
check_optional "P14" "${P14:-$tools/p14/merged.so}"
check_optional "APK14/P14_APK" "${P14_APK:-${APK14:-$tools/p14/stage.apk}}"
check_optional "reference.py" "$tools/reference.py"

printf '\n'
if [ "$fails" -eq 0 ]; then
    echo "环境检查通过：所有必需依赖就绪。"
    echo "接下来：按 README 运行 import.sh，然后 bash test.sh、bash campaign/check.sh、bash build.sh。"
    exit 0
else
    echo "环境检查失败：$fails 项必需依赖缺失，请按上面 [FAIL] 提示安装或设置环境变量，再重新运行本脚本。"
    exit 1
fi
