# 协作与迭代记录

本目录保存 P27 协作轮次的**脱敏摘要**（R2–R7 派工、状态与验收），用于追溯每轮目标、改动范围、回归证据与遗留限制。原始含路径/设备名的完整日志和二进制在本地 `private/archive/`，不进入公开仓库。

- [时间线与派工/巡检台账](archive/timeline-ledger.md)
- [R2 派工](archive/P27-R2/) · [R3](archive/P27-R3/) · [R4](archive/P27-R4/) · [R5](archive/P27-R5/) · [R6](archive/P27-R6/) · [R7](archive/P27-R7/)
- [R7 候选分支摘要（未合并）](archive/P27-R7/candidates.md)

## 当前阶段

- 主分支 `main` 停在 RC4 `e1ebd8d`（0.27-rc4，versionCode 34，协议 0x1b0004），所有主机回归与六进程联机回归以该版本为准。
- R7 四组候选已分别提交到本地分支 `p27/{boss,net,skill,stage}`（基线 e1ebd8d），待评审、集成和下一 RC 真机验证；`main` 暂未合并 R7。
- 本轮公开仓库只包含源码、脚本、测试、ASCII 证据与脱敏记录；原版资源由协作者通过 `import.sh` 本地生成。

## 每轮交付约定

1. 先记录原版函数/表依据，再提交反例与修复；保留失败输入带，不覆盖旧证据。
2. 输出改动文件、复现命令、实测结果、差异归因、未覆盖项与下一步。
3. 跨组接线（`app/runtime.hpp`、`app/Game.java`、`app/native.cpp`）单独列出，由维护者评审后合并。
4. 新增记录放入 `docs/collab/` 前先脱敏：去掉个人路径、会话 ID、设备名、私网地址和密钥。
