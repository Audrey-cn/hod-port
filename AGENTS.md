# Agent / 协作者入口

任何人或编码 Agent 在开始修改本仓库前，按以下顺序阅读并准备环境：

1. [README.md](README.md)：项目定位、快速开始、目录职责与当前阶段。
2. [docs/SETUP.md](docs/SETUP.md)：完整依赖清单、安装命令、环境变量、可选工具与常见报错。
3. [docs/REDLINE.md](docs/REDLINE.md)：必须遵守的 BYOG 红线与禁止提交文件清单。
4. [CONTRIBUTING.md](CONTRIBUTING.md)：分支、PR、验收记录与本地工具约定。

## 环境初始化（Agent 可执行清单）

```sh
# 1) 检查依赖（无副作用，缺失项会以 [FAIL] 列出）
bash scripts/check_env.sh

# 2) 安装必需 Python 包（建议 venv，避免污染系统 Python）
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r requirements.txt

# 3) 确认 ffmpeg 支持 XMA2 解码与 Vorbis 编码；不在 PATH 时导出：
#    export FFMPEG=/absolute/path/to/ffmpeg

# 4) 确认 Android SDK / NDK 环境变量（通常已默认；非默认安装时设置）
#    export ANDROID_HOME=/path/to/android-sdk
#    export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/28.2.13676358"

# 5) 自备合法原版数据后，按 README 运行导入、回归与构建（产物只在本地，禁止提交）
#    bash import.sh "$SRC" "$DLC"
#    bash test.sh
#    bash campaign/check.sh
#    bash build.sh
```

- 可选离线差分/oracle 依赖：`python3 -m pip install -r requirements-optional.txt`，以及 `private/tools/` 下的本地私有对照工具（详见 [docs/SETUP.md](docs/SETUP.md)）。缺少它们不影响常规构建和回归，相关脚本会跳过或提示。
- `private/`、`work/`、`outputs/`、`logs/`、APK、原版数据、音频/图片、二进制与密钥都不得进入 Git 历史。提交前请按 [docs/REDLINE.md](docs/REDLINE.md) 自检。
