# P27 R7 候选分支（未合并）

基线：`main` / `p27-rc4` / `e1ebd8d`。R7 原始改动按组保存在本地分支，评审后可分别合入下一 RC。

| 组 | 分支 | 改动摘要 | 已跑结果 | 限制 |
|---|---|---|---|---|
| 首领 | `p27/boss` | X1dr00/X1dr01/Dra3 共享选招模型接入 `encounter/`，stage5 三形态动作表，Death/Brau/last 弹幕描述符与逐发轨迹 | `x1dr_verify.py` 11700 PASS；`test_select.sh` bosses=5；`test_raid.sh` shots=817 errors=0 | DRA3 细粒度弹体编排、last 内部物理映射、x1dr01 地形射线仍为适配 |
| 联机 | `p27/net` | 有界 `maxPending=32` 预取窗口、`turnEwmaUs` 窗口 4..16、实时非锁存 adaptive、慢链路恢复退出；`app/room.inc` 窗口/边沿日志 | 六进程慢端 speed 0.425→0.994，恢复 0.766→1.000；sync/team all/崩溃恢复/账本回归 PASS | Android 真机与 90Hz 未验；清关极端交错未单独构造 |
| 技能 | `p27/skill` | 命中 XP 表与分类 5/9/10/11 成长接入，每席独立 `Spell` 熟练度，`P27XP/` 编码解码 | `roster/check_dual.sh`、roster/party/core/campaign 回归 PASS；换装切回/重启独立 | `app/Game.java` 存档读写补丁待评审应用；stat12 全局倍率写入方未找到 |
| 机关 | `p27/stage` | `+SearchLight` 初始点亮/地形遮挡光锥、searchSwitch/Rock 规则与绘制，严格自由路线测试 | hazards/locks/machinery/shapes/campaign/route 回归 PASS；180 次自由路线 99 结算 | 原版 6 路扫描/事件 537 仍缺；Rock 加速度页缺失按 100 px/s² 适配 |
