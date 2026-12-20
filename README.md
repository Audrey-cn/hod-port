# Castlevania: Harmony of Despair — Android ARM64 Native Port

BYOG（Bring Your Own Game）源码研究项目：将 PS3 / Xbox 360 原版《恶魔城：绝望的和声》通过静态分析、Arachne 风格模块重编译产物对照和 ARM64 原生 C++ 重实现，做成 Android 原生客户端。

**公开仓库只包含源码、脚本、测试和 ASCII 证据。** 贴图、模型、音频、关卡表、DLC 数据、原版镜像和签名材料均不随仓库分发；每位使用者必须使用自己合法持有的原版游戏包，在本地导入。

- 许可证：[GPL-2.0](LICENSE)
- 依赖与环境配置：[docs/SETUP.md](docs/SETUP.md)（Agent/协作者入口：[AGENTS.md](AGENTS.md)）
- 严格红线：[docs/REDLINE.md](docs/REDLINE.md)
- 协作规范：[CONTRIBUTING.md](CONTRIBUTING.md)
- 协作记录与当前阶段：[docs/collab/README.md](docs/collab/README.md)
- 最新发布标签：`p27-rc4`（`e1ebd8d`），包名 `dev.audrey.hod.native19`，versionCode 34，versionName `0.27-rc4`，联机协议 `0x1b0004`。

## 协作者快速开始

依赖清单、macOS/Linux 安装命令、环境变量和常见报错见 **[docs/SETUP.md](docs/SETUP.md)**。拉取仓库后可先运行 `bash scripts/check_env.sh` 检查本机环境，再按下方步骤操作；编码 Agent 可直接阅读 [AGENTS.md](AGENTS.md)。

前提：拥有一份合法原版包（含 `HoD/game-data/data` 与 DLC 目录 `00000002`）。在仓库根目录执行：

```sh
# 0. 检查依赖并安装 Python 包
bash scripts/check_env.sh
python3 -m pip install -r requirements.txt

# 1. 设置本地原版数据路径（解压包示例）
SRC="/path/to/HarmonyRecomp-Android-0.43-zh-univ/HoD/game-data/data"
DLC="/path/to/HarmonyRecomp-Android-0.43-zh-univ/Android/data/net.dojutsu.harmony/files/user/0000000000000000/58410A7A/00000002"

# 2. 本地生成私有资源（约 70 秒，写入被 .gitignore 忽略的 private/ 等目录）
FFMPEG="/path/to/ffmpeg" bash import.sh "$SRC" "$DLC"

# 3. 主机测试与十章节回放
bash test.sh
bash campaign/check.sh

# 4. 构建 APK（仅本地使用；无原签名时无法覆盖旧安装，请备份存档）
bash build.sh
```

核心依赖摘要：`import.sh` 需要 Python 3（`>=3.9`）、`numpy`、`Pillow` 和支持 XMA2 解码与 Vorbis 编码的 `ffmpeg`（`FFMPEG` 或 `PATH`）。`test.sh` 需要主机 `clang++`（C++20，含 ASan/UBSan）。`build.sh` 还需要 JDK（`javac`、`keytool`）、Android SDK platform `android-35`、Build-Tools `36.0.0`、NDK `28.2.13676358`、`zip`、`openssl`、`shasum`（或 `sha256sum`）；SDK 位置可用 `ANDROID_HOME`、`ANDROID_NDK_HOME`、`NDK_PREBUILT`、`BIN` 覆盖。可选离线差分脚本另需 `requirements-optional.txt`（`unicorn`、`pyelftools`）和本地 `private/tools/` 对照资源，见 [docs/SETUP.md](docs/SETUP.md)。生成产物位于 `private/`（约 171MB，APK 约 164MB），禁止提交。

已验证的基线流程（2026-12-19，以干净检出 + 原版 ZIP 复测）：`import.sh` 生成 332 个资源文件；`test.sh` PASS；`campaign/check.sh` pass=10、112999 tick、1800 次视图检查；`build.sh` 生成 164MB `private/native19.apk`。

## 目录概览

| 目录 | 职责 |
|---|---|
| `app/` | Android Java/JNI、渲染、输入与房间窗口管理 |
| `core/` `party/` `cast/` `roster/` | 角色、装备、技能、复活、合体技与熟练度 |
| `encounter/` `boss/` `raid/` | 首领决策、弹幕、战斗与结算 |
| `hazards/` `machinery/` `topology/` `visibility/` | 机关、移动平台、地形与图层遮挡 |
| `campaign/` `route/` `session/` | 章节回放、双人/多人会话与导航 |
| `lan/` | 六人联机、同步节拍、重连与结算账本 |
| `audio/` `hud/` `loot/` `map/` `actors/` `base/` `sync/` `replay.*` | 资源导入、HUD、掉落、地图和本地回放 |
| `evidence/` | P26 脱敏 ASCII 证据与离线核验脚本 |
| `docs/` | 红线、协作规范与脱敏协作记录 |

## 现状与验证范围

当前主分支处于 P27 RC4：六人原生联机、全章回放、九种合体技独立子对象与显示路径、Death/Brau/last 首领选招、Rock/`+SearchLight` 基础绘制、按持有量与命中 XP 的技能成长、结算重连与持久化均已纳入回归。局中仍有等待与追帧，普通技能/部分首领/部分机关和画面仍有适配逻辑；真机窗口、功耗、触控与多台手机实战待继续验证。

- 离线核验（无需设备）：`python3 -B evidence/check26.py`、`python3 -B evidence/perf.py evidence/wifi26 --read`、`shasum -a 256 -c evidence/inputs.log`。
- 主要模块验证脚本见各目录 `README.md`（如 `lan/README.md`、`hazards/README.md`、`roster/DUAL.md`、`campaign/combat/README.md`）。
- 部分历史差分脚本需要本地私有对照工具（ReX SDK、TU2 镜像、P14 库、只读 stage reader），放在 `private/tools/`，可用环境变量覆盖；普通构建、单机/联机回归不需要它们。

## 控制与联机

- 主菜单选择章节/难度/角色后进入单机，或使用「局域网联机 · 2–6 人」；联机仅使用可信局域网 TCP 48224，房间码用于减少误连，不提供公网中继。
- 触控/手柄：左侧拖动，A 跳，下+A 下穿，X 攻击，Y 技能，B 互动，RB 后撤，R3 缩放；START/返回退出房间。
- 合体：两人贴近约 0.2 秒，上+RT 发起、队友 RT 响应，双方各扣 60 MP；联机中蓝箱生命之水、阵亡骷髅与救援按原生规则。

## 历史里程碑

- `p26-baseline`：导入已验证 P26 源码与证据
- `p27-rc1` / `p27-rc2` / `p27-rc3` / `p27-rc4`：P27 分轮集成（详见 [docs/collab](docs/collab/README.md)）
- R7 候选分支 `p27/{boss,net,skill,stage}`：本地已保存，待评审合并，不改变 `main` 标签

## 维护者立场 · 开放研究

我反对 [Anthropic 对语言模型预训练研究采取的内外差别政策](https://www.anthropic.com/news/expanding-safeguards-ai-research)。我请求 Anthropic 及代表其行事的组织和个人自愿停止将本项目用于模型训练、评测或改进 Claude 和 Claude Code。

这是我作为维护者的个人请求，不改变现有授权，不授予额外权利，也不限制独立开发者选择工具。
