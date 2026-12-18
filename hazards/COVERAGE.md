# P27 SET 机关覆盖与估算清单

统计来自 `private/assets/stage*_set*.dat` 22 份普通/困难 SET 的 2,725 条 placed 对象（60 种名称）。"原版差分"指 `hazards/fire_verify.py`、`gate_verify.py`、`topology/tests/rail_verify.py` 或 `hazards/test_rules.cpp` 中调用 TU2 重编译函数的逐步对照。

| SET 类型 | 数量(普通/困难) | 状态与证据 |
|---|---:|---|
| `firePillar`, `+firePillar` | 17 (8/9) + 50 (25/25) | 原版 `823901E8/82390590/82390A28/82391448` 等 67 对象逐步差分通过。 |
| `moveFloor`, `+moveFloor`, `moveFloor2` | 121 (60/61)+22(12/10)+2(1/1) | 原版 `8239BEB8/8239C2D0/8239CA60/8239C918/82454930` 145 条路径、87,040 步通过；P27 补全联动关闭 522=0 与运行时光轨；R3 `logs/R3/player_r3.cpp` 在 stage5/8/9/10 普通困难验证两席同帧乘客与席位掉线释放。 |
| `switch` | 74 (37/37) | 原版 `823A7B80/823A7E18/823A82D0` 对照；P27 修正初始 ON 电平与子对象交付帧。 |
| `footSwitch` | 96 (48/48) | 原版 `823925F0/82392850/82392C40` 对照；P27 修正实机 word1=0 非自锁松开序列及 6 帧按下/松开。 |
| `+bossDoor`, `bossDoor`, `+shutterV`, `+shutterH`, `shutterH` | 82+8+66+2+2 | 原版闸门 12,000 帧与 `test_rules` 双向/释放通过；所属开关联动顺序已测。 |
| `turnFloor` | 42 (21/21) | 原版 `823AB2A0` 状态/计时差分通过；玩家承托位移仍为原生近似。 |
| `guillotine` | 43 (19/24) | **R3 已按正确类对照**：原 vtable `0x821e7158` loader `823A0A20`、update `823A0D68`（相位 2π/period、5° 交叉窗 `0x821d5fbc`）；`logs/R3/blade_verify.py` 真实普通/困难参数及反向/边缘全通过，轨迹/窗口原版对照；碰撞仍用 pivot→endpoint 线段±18 近似（`823A1690` 3 段几何未完整反解）。R2 把 `8239FCD8` 错用于 guillotine，已在 R3 移到 `furiko`。 |
| `+ceilingEgypt` | 14 (7/7) | **R3 状态机对照**：共享 `8239D2B8`/handler `8239D640` 经 `logs/R3/ceiling_verify.py` 真函数逐 tick 差分（subtype0 开关武装单次循环、关电平忽略、回收清除）；下落 g=800、回弹0.5、保持1.5s、回收80px/s、后等1s 为原常量。下落极限用 map.floor 近似 `82377208/82377178`；命中盒宽度仍沿用端口估算。 |
| `footBreakFloor` | 42 (21/21) | **R3 原函数对照**：`82391AD0/82391D58/82392140/823D3330` 在 `logs/R3/floor_verify.py` 逐步差分通过：接触 516 计数、`min(count,4)*0.25` 推进 24 动画 tick×帧时长 `0x821d4848`（97/49/25 tick）、6 tick 碎屑、state4 永久隐藏、无 180 重生、props 重建复位；`player_r3` 真实玩家单/双席普通困难通过。state0/1 资源加载与 state3 控制器用等价模型模拟。 |
| `ceilingGuillotine`, `ceilingPocky` | 12 (6/6) + 6 (3/3) | **R3 状态机对照**：subtype1 按 SET float4 延迟自动循环，共享 `8239D2B8` 原函数差分通过（普通/困难真实延迟 0.1..1.5s 与边缘距离）；命中盒宽度 10/22 与伤害 raw 仍未入原版碰撞 descriptor（`8239D6B0` 常量页缺失）。 |
| `ironMaiden` | 22 (11/11) | **估算**：伤害周期 150 帧中 20 帧开启、伤害盒宽度本地拟合。 |
| `rotateNeedle` | 20 (10/10) | **估算**：四向/双向楔形命中由本地几何计算。 |
| `furiko` | 18 (9/9) | **R3 原函数对照**：`8239FCD8/8239FF40/823A03A8` 轨迹（表长 {96,160,224,288,224}、普通/困难参数、负振幅、相位边缘）差分通过；`823A0480` 命中方形中心 endpoint、半宽 12(type0..3)/25(type4) 用原函数反解并接入 `strikes`。R2 旧余弦近似废弃。 |
| `bell` | 6 (3/3) | **估算**：摆动角度与武器命中盒为本地近似。 |
| `chandelier` | 6 (3/3) | **估算**：静态支撑与 12 帧画幅；无伤害与坠落逻辑。 |
| `PushBox` | 12 (6/6) | **估算**：重力 0.235、最大 6、推挤位移为原生近似。 |
| `+hammer`, `++attackSwitch` | 2 (1/1)+2 | **估算**：杠杆摆动本地 120 帧正弦，不造成首领伤害；开关联动由 P27 pending 承接。 |
| `+SearchLight` | 4 (2/2) | **未完成**：只保留开关状态起始帧，无扫描/光照/命中实现。 |
| `searchSwitch`, `+lightningWeather` | 42 (21/21)+2 | **未实现**：SET 解析未创建对象，闪电天气与延迟联动缺失。 |
| `menuSwitch` | 70 (35/35) | **未实现**：P26 未解析，菜单/机关状态未接入。 |
| `setItem` | 20 (10/10) | **未实现**：未解析。 |
| `Rock` | 10 (5/5) | **未实现**：未解析。 |
| `balance` | 4 (2/2) | **未实现**：未解析。 |
| `diffusionFloor` | 4 (2/2) | **未实现**：未解析。 |
| `piano`, `viscera` | 2 (1/1)+2 | **未实现**：未解析。 |
| `clockHand` | 4 (2/2) | **未完成**：仅绘制旋转，无指针伤害。 |
| `light`, `+light`, `warpMirror`, `warpFrame` | 12+8+8+28 | 状态/传送查表已接线；P27 修正 `+light` 关闭恢复到原出口；无原版逐帧对照。 |
| `cellController` | 116 (58/58) | 导出图集/尺寸/踏面支撑已有 `test_atlas.py` 与 `test_devices`；无伤害破坏逻辑。 |
| `attackBreakWall`, `+eraseWall` | 114+12 | 破墙遮罩接线通过布局测试；无逐帧遮挡/碎片动画原版对照。 |
| `enemySwitch` | 18 (9/9) | 房间占用锁与首领门接线通过 `test_locks.sh`；无原版逐帧对照。 |
| `machinery` (`+drawBridge`, `+elevator`, `+sluice`) | 2+4+2 | 原版绘制函数 `823B0530/823B2808/823B5100` 参数核对；运动/载人/水位为原生拟合，呼梯门禁声音未还原。 |
| `treasureBox`, `fafniFloor`, `gearobj`, `gear0`, `opdObject`, `candle`, `candleDlc`, `snow`, `cloud` | 见统计 | 奖励/视觉/静态支撑；非机关状态机，本轮未改。 |

其余装饰类不改变碰撞或伤害。上表"估算/未实现"即为当前剩余差距，优先顺序仍为联动、伤害、移动平台乘客和触发顺序。

R3（2026-12-18）新增原函数差分脚本：`logs/R3/blade_verify.py`（furiko+guillotine）、`logs/R3/floor_verify.py`（footBreakFloor）、`logs/R3/ceiling_verify.py`（ceiling 共享状态机）、`logs/R3/furiko_shape.py`（命中方形反解）与真实玩家/多人测试 `logs/R3/player_r3.cpp`。剩余估算重点：`82...` 见 `logs/R3/REPORT.md` 限制节；guillotine 3 段碰撞几何、ceiling 命中盒/伤害 raw、其余未列机关类型仍是下一步。
