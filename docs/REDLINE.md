# 红线文件与提交规范

本项目是 **BYOG（Bring Your Own Game）源码研究仓**：运行时需要的贴图、模型、音频、关卡表、DLC 数据、原版镜像及签名材料都由每位协作者/使用者从自己合法持有的原版安装包在本地生成，绝不进入 Git 历史、Issue、PR、Release 或任何线上附件。

## 禁止提交（红线）

1. **原版游戏数据与提取物**：`default.xex`、`default.xexp`、`*.dll`、`*.xwb`、`*.xsb`、`*.xgs`、`*.opd`、`*.arc`、`*.dds`、`*.hit2`、`*.ogg`/`*.wav`/`*.mp3`、原始 `*.dat`/表数据，以及任何 `private/` 下由 `import.sh` 生成的派生资源。
2. **安装包与二进制**：`*.apk`、`*.aab`、`*.so`/`*.dylib`/`*.dll`、`*.bin`、`*.raw`、`*.pack`、可执行测试二进制、`verify.dSYM`。
3. **签名与密钥**：`*.jks`、`*.keystore`、`*.pem`、`*.key`、`*.pass`、`key.pass`、签名目录、任何 token/凭据。
4. **私有工作区与日志**：`work/`、`outputs/`、`logs/`、`private/`；设备 ADB 日志、原始抓屏/录屏/截图、个人主目录绝对路径（`/Users/...` 等）、局域网 IP、会话 ID、账号/密钥信息。
5. **原版攻略/下载链接与版权截图**：不提供原版游戏下载或解包地址；不提交完整章节画面、原美术截图或原音频。
6. **不规范的验收**：不得为过测试而删减断言、跳过失败用例、降低画质/精度、伪造通过结果或修改历史证据。

## 协作者本地应做的

```sh
git clone https://github.com/Audrey-cn/hod-port.git
cd hod-port
# 检查并安装环境依赖（详见 docs/SETUP.md / AGENTS.md）
bash scripts/check_env.sh
python3 -m pip install -r requirements.txt
# 将自有原版包解压后的 game-data/data 与 DLC 00000002 传参
bash import.sh "$SRC" "$DLC"
bash test.sh
bash build.sh          # 生成 private/native19.apk，仅留在本地
```

- `import.sh` 会在 `.gitignore` 覆盖的 `private/`、`actors/private`、`boss/private`、`roster/private` 中生成资源，**不会**也不需要提交。
- 目录里缺省的私有对照工具（ReX SDK、TU2 镜像、P14 库、stage reader）放在 `private/tools/`，同样不提交；没有它们时普通构建/测试仍可运行，相关差分测试按脚本提示跳过或需要自行准备。
- 提交前自检：

```sh
git status --short
git ls-files | grep -E '\.(apk|aab|xex|xexp|dds|opd|arc|hit2|ogg|wav|png|jks|keystore|pem|key|pass|bin|raw|pack)$' || true
git grep -nE '/Users/|/home/|192\.168\.' || true
```

发现误加文件时使用 `git rm --cached <path>` 并重新提交，不要用 `git reset --hard` 抹掉别人的未提交改动。

## PR 红线清单

- [ ] 只包含源码、脚本、测试、脱敏文档与 ASCII 日志；无 `private/`、`work/`、`outputs/`、`logs/`。
- [ ] 未新增 APK、原版数据、图片/音频、二进制、密钥或含个人路径的文件。
- [ ] 运行时行为改动附对应单元测试/回放结果和未覆盖限制说明。
- [ ] 共享协议/摘要变更在说明里标注兼容性；不靠逐章特判或弱化测试通过。
- [ ] 所有命令/路径使用仓库相对路径或环境变量，不写个人主目录。
