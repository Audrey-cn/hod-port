# 协作与提交指南

## 分支与 PR

1. 从 `main` 新建短分支：`git switch -c p27/<theme>-<yourname>`。
2. 保持改动聚焦，不直接 push 到 `main`。提 PR 前跑与改动相关的测试，并在 PR 描述中写：原版依据/函数地址、复现命令、实测结果、未覆盖限制。
3. 联机和状态摘要相关的改动必须同版本对齐，并在 PR 中写明摘要/协议是否变化。
4. 需要跨组接线（`app/runtime.hpp`、`app/Game.java`、`app/native.cpp`）时单独列清单，由维护者合并。
5. 红线文件与提交检查见 [docs/REDLINE.md](docs/REDLINE.md)。

## 验收记录与记录留存

- 每轮任务/验收摘要在 `docs/collab/`（已脱敏）。原始大日志、截图、APK 留在本地 `private/archive/` 或 `private/`，不进入公开仓库。
- 可使用 GitHub Issues 记录待办/缺陷，Pull Request 记录改动与评审，Release 只放源码包，不放游戏数据或 APK。
- 项目进度：当前主分支为 `main`，最新 RC 标签 `p27-rc4`（`e1ebd8d`），P27 R7 四组候选分支已本地保存但未合并，需评审后进入下一 RC。

## 本地开发环境与工具（不随仓库分发）

- 完整依赖清单、macOS/Linux 安装步骤、环境变量和常见报错见 [docs/SETUP.md](docs/SETUP.md)；可先运行 `bash scripts/check_env.sh` 自检。
- 必需依赖摘要：Python 3（`>=3.9`）+ `numpy` + `Pillow`（`requirements.txt`）；支持 C++20 与 ASan/UBSan 的主机 `clang++`；JDK（`javac`、`keytool`）；Android SDK platform `android-35`、Build-Tools `36.0.0`、NDK `28.2.13676358`（可用 `ANDROID_HOME`、`ANDROID_NDK_HOME`、`NDK_PREBUILT`、`BIN` 覆盖）；FFmpeg（需支持 XMA2 解码和 Vorbis 编码，`FFMPEG` 或 `PATH`）；`zip`、`openssl`、`shasum`（或 `sha256sum`）。
- 可选离线差分/oracle 依赖：`requirements-optional.txt`（`unicorn`、`pyelftools`），以及 `private/tools/rex-sdk`、`private/tools/rex-gen`、`private/tools/tu2_image.bin`、`private/tools/p14/{merged.so,stage.apk}`、`private/tools/stage-test`、`private/tools/reference.py`。脚本支持对应环境变量 `REX_SDK`、`REX_GEN`、`TU2_IMAGE`、`P14`、`APK14`、`P14_APK`、`STAGE_READER`、`LOCAL_STAGE_READER`、`HOD_TOOLS` 覆盖。
- 许可证：GPL-2.0，见 `LICENSE`。
