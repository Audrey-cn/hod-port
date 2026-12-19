# 协作者环境配置与依赖清单

本文件说明运行 `import.sh` → `test.sh` → `campaign/check.sh` → `build.sh` 所需的全部宿主依赖、安装方法、验证方式与可选工具。由人类或 Agent 按本节执行即可完成环境初始化；如需逐项自检，运行：

```sh
bash scripts/check_env.sh
```

> 项目脚本为 Bash + POSIX 路径约定，支持 macOS 与 Linux。Windows 请使用 WSL2（Ubuntu）或等价的 Linux 环境。所有原版游戏数据与生成的 APK 仅保留在本地 `private/` 等被 `.gitignore` 忽略的目录，禁止提交（见 [REDLINE.md](REDLINE.md)）。

## 1. 依赖总表

| 类别 | 依赖 | 用途 | 必需性 | 参考/已验证版本 |
|---|---|---|---|---|
| 基础命令 | `bash`、`zip`、`openssl` | 脚本执行、打包 APK、生成本地临时签名密钥 | 必需 | macOS 自带 / 发行版 `zip`、`openssl` |
| 基础命令 | `shasum` 或 `sha256sum` | `build.sh` 计算 APK SHA-256 | 必需 | 任一；`build.sh` 已支持回退 |
| Python | Python 3 | `import.sh` 全部导入器、测试辅助、离线检查、`build.sh` 生成片段 | 必需 | 已验证 `3.9.6`；建议 `>=3.9` |
| Python 包 | `numpy` | 地图/可见性/音效等导入与验证脚本 | 必需 | `2.0.2`（`requirements.txt`） |
| Python 包 | `Pillow` | 贴图/图集/精灵处理 | 必需 | `11.3.0`（`requirements.txt`） |
| 音视频 | `ffmpeg`（XMA2 解码 + Vorbis 编码） | `import.sh` 解码 XWB/XMA2 音效与 BGM 并编码 OGG | 必需 | 已验证 `6.0`（含 `xma2` 解码与 `libvorbis` 编码） |
| C++ | 主机 `clang++`（C++20，ASan/UBSan） | `test.sh`、`campaign/check.sh`、多数模块回归 | 必需 | Apple Clang `21.0.0` |
| Java | `javac`（支持 `--release 8`）与 `keytool` | 编译 `app/Game.java`；生成本地临时签名密钥 | 必需 | OpenJDK `21.0.13.1`（JDK 17+ 一般可用） |
| Android SDK | Platform `android-35`（`android.jar`） | `javac` / `d8` / `aapt2` 编译与链接 | 必需 | `platforms/android-35` |
| Android SDK | Build-Tools `36.0.0`（`aapt2`、`d8`、`zipalign`、`apksigner`） | APK 资源链接、dex、对齐与签名 | 必需 | `build-tools/36.0.0` |
| Android SDK | NDK `28.2.13676358`（r28c） | 交叉编译 `arm64-v8a` 原生库 `libhod19.so` | 必需 | 已验证 `28.2.13676358`（`darwin-x86_64` 预编译目录） |
| 真机工具 | `adb` | 安装 APK、抓屏、性能与真机回归 | 可选 | 仅真机测试需要 |
| Python 包 | `unicorn`、`pyelftools` | 仅 `roster/check_*.py`、`encounter/oracle.py`、`loot/check_chests.py`、`topology/tests/*` 等离线差分/oracle | 可选 | `unicorn 2.1.4`、`pyelftools 0.32`（`requirements-optional.txt`） |
| 私有对照资源 | ReX SDK、TU2 镜像、P14 库/APK、stage reader 等 | 仅历史差分与 P14 对照脚本，不随仓库分发 | 可选 | 见第 4 节 |

## 2. 一次性安装示例

### 2.1 macOS

- 安装 Xcode Command Line Tools（提供 `clang++`、`git`、`openssl`、`zip`、`shasum`、`python3`）：
  ```sh
  xcode-select --install
  ```
- Python 依赖（若系统 Python 的 pip 受限，使用本地 venv 并将 `python3` 指向该环境）：
  ```sh
  python3 -m venv .venv
  . .venv/bin/activate
  python3 -m pip install -r requirements.txt
  # 可选：离线差分/oracle 脚本
  # python3 -m pip install -r requirements-optional.txt
  ```
- FFmpeg（需要含 `xma2` 解码和 `libvorbis` 编码的完整构建）：
  ```sh
  brew install ffmpeg
  ffmpeg -hide_banner -decoders | grep -i xma2
  ffmpeg -hide_banner -encoders | grep -i vorbis
  ```
  若本机没有 `PATH` 中的 `ffmpeg`，可在运行时显式指定 `FFMPEG=/path/to/ffmpeg`（`import.sh` 和 `audio/export_audio.py` 均读取该变量）。
- JDK（若系统未自带 `javac`/`keytool`）：
  ```sh
  brew install openjdk@21
  ```
- Android SDK 组件（可使用 Android Studio SDK Manager，或命令行 `sdkmanager`）：
  ```sh
  sdkmanager --licenses
  sdkmanager "platform-tools" "platforms;android-35" "build-tools;36.0.0" "ndk;28.2.13676358"
  export ANDROID_HOME="$HOME/Library/Android/sdk"
  ```
  `build.sh` 未设置 `ANDROID_HOME` 时默认使用 `$HOME/Library/Android/sdk`。

### 2.2 Linux（Debian / Ubuntu 示例）

```sh
sudo apt-get update
sudo apt-get install -y python3 python3-pip python3-venv clang \
  openjdk-21-jdk-headless ffmpeg zip openssl coreutils
python3 -m venv .venv && . .venv/bin/activate
python3 -m pip install -r requirements.txt
# 可选：python3 -m pip install -r requirements-optional.txt
```

Android SDK 组件同上：
```sh
export ANDROID_HOME="$HOME/Android/Sdk"
sdkmanager --licenses
sdkmanager "platform-tools" "platforms;android-35" "build-tools;36.0.0" "ndk;28.2.13676358"
```

Linux 上需确认 `zip`、`openssl` 等基础工具已安装；若未安装 `shasum`，`build.sh` 会回退到 `sha256sum`。

## 3. 环境变量

### 3.1 常用路径覆盖

| 变量 | 作用 | 默认/说明 |
|---|---|---|
| `ANDROID_HOME` | Android SDK 根目录 | `$HOME/Library/Android/sdk`（macOS）；Linux 建议显式设置 |
| `ANDROID_NDK_HOME` | NDK 根目录 | `$ANDROID_HOME/ndk/28.2.13676358` |
| `NDK_PREBUILT` | NDK 预编译宿主目录名 | `${uname 小写}-x86_64`，如 `darwin-x86_64` / `linux-x86_64` |
| `BIN` | 直接指定 NDK `bin` 目录（内含 `aarch64-linux-android28-clang++`） | `$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/$NDK_PREBUILT/bin` |
| `FFMPEG` | 指定 ffmpeg 可执行文件绝对路径 | 优先于 `PATH` 中的 `ffmpeg` |
| `CXX` | 可选，指定主机 C++ 编译器 | 默认 `clang++`（仅部分模块测试脚本读取） |
| `HOD_SIGNING_DIR` | 使用已有本地签名目录（需含 `native.jks` 与 `key.pass`） | 未设置时 `build.sh` 在 `private/` 下自动生成本地测试密钥 |
| `STAGE` | 部分测试/回放脚本的本地资源目录 | 默认 `private/assets`（或脚本所在相对目录） |
| `ANDROID_SERIAL` | `evidence/perf.py` 真机性能采集指定设备 | 仅真机性能脚本需要 |

> 当前 `build.sh` 只读取 `ANDROID_HOME` / `ANDROID_NDK_HOME`，不会自动读取 `ANDROID_SDK_ROOT`；使用非默认安装位置时请导出上述变量。

### 3.2 可选私有对照工具变量

这些变量仅影响历史差分/oracle 脚本，普通流程无需设置。默认从 `private/tools/` 或 `HOD_TOOLS` 读取（详见第 4 节）：

| 变量 | 对应工具 | 默认位置 |
|---|---|---|
| `REX_SDK` | ReX SDK 源码根 | `<repo>/private/tools/rex-sdk` |
| `REX_GEN` | 已生成 PPC 重编译代码根 | `<repo>/private/tools/rex-gen` |
| `TU2_IMAGE` | 镜像提取文件 | `<repo>/private/tools/tu2_image.bin` |
| `STAGE_READER` / `LOCAL_STAGE_READER` | 只读 stage reader | `<repo>/private/tools/stage-test` |
| `P14` | P14 ARM64 主库 | `<repo>/private/tools/p14/merged.so` |
| `APK14` / `P14_APK` | P14 APK | `<repo>/private/tools/p14/stage.apk` |
| `HOD_TOOLS` | 放置 `reference.py` 等辅助模块的目录 | `<repo>/private/tools` |

## 4. 可选差分与私有对照工具

下列资源**不在公开仓库**，仅当需要复核历史原版函数对照时使用；缺失时普通构建、`test.sh`、`campaign/check.sh` 和六人联机主机回归仍可运行，相关脚本会提示缺少工具或跳过对应项。

- `unicorn`、`pyelftools`：`pip install -r requirements-optional.txt`（用于模拟执行 ARM64/P14 或解析 ELF/APK）。
- `private/tools/reference.py`：本地只读参考辅助模块（`HOD_TOOLS` 可覆盖所在目录）。
- `private/tools/p14/merged.so`、`private/tools/p14/stage.apk`：经核验的 P14 ARM64 主库与 APK。
- `private/tools/stage-test`：只读 stage reader。
- `private/tools/rex-sdk`、`private/tools/rex-gen`、`private/tools/tu2_image.bin`：用于 `campaign/combat/*_verify.py`、`hazards/gate_verify.py` 等原版函数对照。

不应在公开 PR 中提交上述任何文件或原版数据。

## 5. 准备原版数据

BYOG 前提：你拥有合法的原版游戏安装包。`import.sh` 需要两个目录：

1. `SRC`：包含 `HoD/game-data/data` 的本体数据目录。
2. `DLC`：扩展包目录，默认可按 `SRC` 相对路径自动推导，也可显式传入：
   `<...>/Android/data/net.dojutsu.harmony/files/user/0000000000000000/58410A7A/00000002`

示例：

```sh
SRC="/path/to/HarmonyRecomp-Android-0.43-zh-univ/HoD/game-data/data"
DLC="/path/to/HarmonyRecomp-Android-0.43-zh-univ/Android/data/net.dojutsu.harmony/files/user/0000000000000000/58410A7A/00000002"

bash import.sh "$SRC" "$DLC"
bash test.sh
bash campaign/check.sh
bash build.sh
```

- 若 `ffmpeg` 不在 `PATH`：
  ```sh
  FFMPEG=/path/to/ffmpeg bash import.sh "$SRC" "$DLC"
  ```
- `import.sh` 约 70 秒，生成 `private/assets`（约 171MB / 332 个资源文件）以及 `actors/private`、`boss/private`、`roster/private` 等本地派生资源；这些目录均被 `.gitignore` 忽略。
- `build.sh` 输出 `private/native19.apk`（约 164MB）及本地签名材料；同样禁止提交。

## 6. 自检与常见问题

### 6.1 环境自检

```sh
bash scripts/check_env.sh
```

检查项包括基础命令、Python 版本与 `numpy`/`Pillow`、ffmpeg 的 `xma2` 解码与 Vorbis 编码能力、Android SDK 35、Build-Tools 36.0.0、NDK 28.2.13676358，以及可选的 `adb`、`requirements-optional.txt` 包和 `private/tools`。

### 6.2 常见报错

| 现象 | 原因与处理 |
|---|---|
| `Set FFMPEG to a local ffmpeg with XMA2 and Vorbis support` | 本机 `PATH` 无 ffmpeg 或缺少 XMA2/Vorbis。安装完整 ffmpeg 或导出 `FFMPEG=/abs/path/to/ffmpeg`，并用 `ffmpeg -decoders` / `-encoders` 确认 |
| `No module named numpy` / `PIL` | 未安装脚本所在 Python 环境的依赖；执行 `python3 -m pip install -r requirements.txt`，或激活 `.venv` |
| `aarch64-linux-android28-clang++: No such file or directory` | 未安装 NDK `28.2.13676358`，或 `ANDROID_HOME`/`ANDROID_NDK_HOME`/`BIN` 路径错误；`bash scripts/check_env.sh` 可定位 |
| `build-tools/36.0.0/aapt2 ... not found` | 未安装 Build-Tools 36.0.0 或 `ANDROID_HOME` 指向错误 |
| `javac: invalid flag: --release` 或找不到 `javac` | 安装 JDK 17+（推荐 OpenJDK 21）并确认 `PATH` 中是 `javac` |
| `build.sh` 运行但签名/覆盖旧包失败 | 本地无原签名密钥；使用 `HOD_SIGNING_DIR` 指向含 `native.jks`、`key.pass` 的目录，或卸载旧包/备份存档后重装 |
| 差分脚本提示缺少 `REX_SDK`/`P14`/`unicorn` 等 | 属于可选私有对照工具，不影响普通构建与回归；按脚本提示准备或跳过 |
| 导入输出文件缺失或 Git 提示 `private/` 未跟踪 | 正常现象：派生资源不应提交，继续编辑源码/脚本即可 |
