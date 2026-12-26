# Agent / 协作者入口

- 按任务查阅 [README](README.md)（定位与构建）、[环境准备](docs/SETUP.md)（依赖及环境变量）和 [贡献指南](CONTRIBUTING.md)（开发与验收）。涉及原版资源或提交时遵守 [BYOG 红线](docs/REDLINE.md)。
- 环境准备或排障先运行 `bash scripts/check_env.sh`。需要安装依赖时按环境文档使用项目 `.venv`，自备合法原版数据，按 README 运行适用的 `import.sh`、`test.sh`、`campaign/check.sh` 或 `build.sh`。XMA2/Vorbis、Android SDK/NDK 版本及配置见环境文档。
- 离线差分/oracle 按需安装 `requirements-optional.txt` 并使用 `private/tools/` 的本地对照工具。缺少可选依赖时，常规构建和回归仍可运行。
- `private/`、`work/`、`outputs/`、`logs/`、APK、原版数据、音频/图片、二进制与密钥都不得进入 Git 历史。提交前请按 [docs/REDLINE.md](docs/REDLINE.md) 自检。
