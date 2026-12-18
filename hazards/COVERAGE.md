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
| `guillotine` | 43 (19/24) | **R4 完整原版对照**：R3 loader `823A0A20`/update `823A0D68`/5° 窗轨迹保留；R4 反解 `823A1690` 为三段轴对齐命中盒（主盒半宽10中心 pivot+R(0,len+36)，侧盒半宽5中心 pivot+R(∓18,len+32)），`logs/R4/guil_verify.py` 原函数 12 组差分（含真实 stage09/stage07 参数与反向）PASS，生产 `GuillotineDrive::boxes`/`strikes` 已替换旧线段±18近似。 |
| `+ceilingEgypt` | 14 (7/7) | **R4 锚点+命中盒原版对照**：R3 状态机停留（`8239D2B8`/`8239D640`，g=800、回弹0.5、保持1.5s、回收80、后等1s）；R4 校核 loader `8239CF58` `+268=SET y+anchor`、anchor getter `8239E078=32/8239EE30=40/Pocky=0`，8239DF68 盒 x±48 y base-24..+4；`logs/R4/ceiling_shape.py` 18 真实普通/困难对象×3偏移与原函数差分 PASS。下落极限用 map.floor 近似 `82377208/82377178`；伤害 raw 缺 0x828F7B08 数据页（仍为限制）。 |
| `footBreakFloor` | 42 (21/21) | **R3 原函数对照**：`82391AD0/82391D58/82392140/823D3330` 在 `logs/R3/floor_verify.py` 逐步差分通过：接触 516 计数、`min(count,4)*0.25` 推进 24 动画 tick×帧时长 `0x821d4848`（97/49/25 tick）、6 tick 碎屑、state4 永久隐藏、无 180 重生、props 重建复位；`player_r3` 真实玩家单/双席普通困难通过。state0/1 资源加载与 state3 控制器用等价模型模拟。 |
| `ceilingGuillotine`, `ceilingPocky` | 12 (6/6) + 6 (3/3) | **R4 锚点+命中盒原版对照**：subtype1 自动延迟循环保留 R3 状态机差分；R4 修正 anchor +40/+0 基点与释放盒：Guillotine x±9 y base-24..+4，Pocky x±8 y base-64..base；`logs/R4/ceiling_shape.py` 与 `logs/R4/ceiling_verify.log` PASS。伤害 raw 缺 0x828F7B08 数据页（仍为限制）。 |
| `ironMaiden` | 22 (11/11) | **估算**：伤害周期 150 帧中 20 帧开启、伤害盒宽度本地拟合。 |
| `rotateNeedle` | 20 (10/10) | **估算**：四向/双向楔形命中由本地几何计算。 |
| `furiko` | 18 (9/9) | **R4 复核**：`8239FCD8/8239FF40/823A03A8/823A0480` 原函数对真实 s4 @594,2000 type0 tick0..230 端点与方形（半宽12/25）逐 tick 差分 PASS；tick230 旧带玩家盒在原版方形内、tick229 不在，确认 s4 首差为真实命中。R3 全参数差分保留。 |
| `bell` | 6 (3/3) | **估算**：摆动角度与武器命中盒为本地近似。 |
| `chandelier` | 6 (3/3) | **估算**：静态支撑与 12 帧画幅；无伤害与坠落逻辑。 |
| `PushBox` | 12 (6/6) | **估算**：重力 0.235、最大 6、推挤位移为原生近似。 |
| `+hammer`, `++attackSwitch` | 2 (1/1)+2 | **估算**：杠杆摆动本地 120 帧正弦，不造成首领伤害；开关联动由 P27 pending 承接。 |
| `+SearchLight` | 4 (2/2) | **R6 画面/时序部分完成**：原 loader 823BF7F8 word0==1 初始点亮、footSwitch 6 tick 交付、真实地形向上遮挡 beamLength（stage00_07=144）、原 hd_search00_00 光柱纹理生成圆锥顶点 + 发射器原 OPD（mechanisms id86/88/89）；原 823C1728 6索引扫描/823C01C0 事件537/伤害与 id90 圆环未完整实现。`logs/R6/REPORT.md`。 |
| `searchSwitch`, `+lightningWeather` | 42 (21/21)+2 | **未实现**：SET 解析未创建对象，闪电天气与延迟联动缺失（searchSwitch 823A4A08/823A4D58 原函数已核对发 521 事件；R6 未改）。 |
| `menuSwitch` | 70 (35/35) | **未实现**：P26 未解析，菜单/机关状态未接入。 |
| `setItem` | 20 (10/10) | **未实现**：未解析。 |
| `Rock` | 10 (5/5) | **R6 部分完成**：823A3680/823A3858 周期(word4*0.1s：5/8 normal，3 或5 hard)、方向 word0、计数 word8；弹体 82508B38/82509048 水平加速/25s/paobj action0(mechanisms id85) 绘制与 opaque 判定[-8,7]×[-25,0]；加速常量页 0x829006d4 缺失按100px/s²上限400；伤害 `rockHits` 待 runtime updateProps 接线。`logs/R6/REPORT.md`。 |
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

R4（2026-12-18）新增/更新原函数差分：`logs/R4/furiko_verify.py`（真实 s4 端点+方形+s4命中窗）、`logs/R4/guil_verify.py`（823A1690 三段盒 12 组）、`logs/R4/ceiling_shape.py`（loader anchor+18 真实对象×3偏移），并保留 R3 `blade_verify.py`/`floor_verify.py`/`ceiling_verify.py` 与 `player_r3` 重编回归。新合法按键与首差见 `logs/R4/REPORT.md`：s4/s6 新带 10/10、第一章困难 entry/clear 双验证。剩余估算重点仍为 COVERAGE 表中 ironMaiden/rotateNeedle/bell/chandelier/PushBox/hammer/attackSwitch/clockHand/SearchLight/searchSwitch/menuSwitch/setItem/Rock/balance/diffusionFloor/piano/viscera 及 ceiling 伤害 raw 数据页。
