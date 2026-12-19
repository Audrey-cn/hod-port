# P26 机关与首领房通行测试

在原生工程根目录运行现有导入流程后，执行 `bash hazards/test.sh`。测试使用本机 Clang C++20、AddressSanitizer 和 UndefinedBehaviorSanitizer。默认读取 `private/assets`。如已设置 `STAGE`，它必须指向包含 11 章普通与困难 SET 和 HIT2 的合并目录。

## 数据与运行逻辑

- `export_devices.py` 从本机 OPD、CSR、COL、DDS 和扩展包导出 `devices23` 图集。大幅的密室遮挡图按原点分块，跨帧复用同一像素区域。原图、附加数据与图集保存在用户本机。
- `Mechanisms` 按 SET 的嵌套深度保留控制关系。拉杆、踏板和敌人开关可控制多个子对象。反向首领门按下边缘定义，竖闸和横闸按闭合区域裁剪。密室遮挡绑定具体破墙坐标，使用同一素材的其他墙不受影响。
- `MovingFloors` 支持 `moveFloor`、子级 `+moveFloor` 和 `moveFloor2`。导入时核对每个 OPD 动作的碰撞宽度。联动导轨在对应开关触发前停留在起点。多人共用同一逻辑时钟。
- 第三章的细胞踏面使用 SET 中的组尺寸和 OPD 画幅。当前规则将它们作为持续存在、可单向穿过的平台。金箱位置查询与玩家落脚使用同一表面。第四章用原镜面连接首领房。
- `props.digest()` 涵盖联动时间、机关命中记录、推箱位置和速度。共享战斗结算单独运行 `python3 -B session/run.py --battle --asan`。

## 原版代码对照

在原生工程根目录运行以下命令。变量 `SRC` 指向本机 HoD 的 `game-data/data`。要求导入 22 份 SET 与 HIT2，并准备好本地 `private/tools/stage-test`、ReX SDK 和 TU2 重编译代码（可用 `STAGE_READER`、`REX_SDK`、`REX_GEN` 指定）。对照程序使用临时目录，生成的原版函数与游戏数据不进入运行时。

```sh
python3 -B hazards/gate_verify.py "$SRC"
python3 -B hazards/fire_verify.py "$SRC"
python3 -B topology/tests/rail_verify.py "$SRC"
bash hazards/test_locks.sh
```

- `pillar.hpp` 对照 TU2 的 823901E8、82390590、82390A28、82391448、82390DA0、82390EB0 和 82583368。原版与原生侧分别读取相同的方向、射程、控制方式、初始开关和两段时长。自动射程按 HIT2 的非零瓦片终止。逐步比对探测坐标、开关延迟、喷射余焰、分段位移、缩放、透明度与伤害矩形。共覆盖 67 个 SET 对象及 96 组组合，共 58,680 帧、432,360 个分段状态。
- `topology/rail.hpp` 对照 TU2 的 8239BEB8、8239C2D0、8239CA60、8239C918 和 82454930。保留原版的单精度运算顺序，正反向轨道、折返、闭环和剩余位移跨节点共用一套算法。22 个联动平台等到拉杆完成动作后才启动。145 条轨道中 9 条静止仅比对原版初始位置，136 条动态轨道比对 87,040 步和 566 条控制消息。其中 24,072 个位置还与生产用 `MovingFloors` 直接核对。
- `gate_verify.py` 分别检查 12,000 帧闸门、240 帧拉杆与踏板、700 帧翻转地板和 70 帧踏板松开序列。火柱和轨道的事件由对照程序发送，闸门和拉杆单独检查。当前缺少 TU2 原始常量页，测试从经校验的基础版本映射对应常量，并提供加载完成、地形和资源回调。未对照全局随机数、全机调度、音效与最终画面。P27 增加了开关广播电平断言：拉杆/踏板完成动作时，522 消息携带新绝对电平（含初始 ON 拉杆的首次关闭为 0）；踏板 82392850 状态机按 0.1 s 按下与 0.1 s 松开、byte252 重新武装和 byte236/word1 自锁位核对。火焰帧、翻转及抖动采用本地确定性序列，不参与伤害。

## 验证边界

`test_devices.cpp` 对每种布阵提供一个入口位置和必要的开关位置。它用真实地图、移动平台和机关求解器移动至金箱，分别检查击破前后的交互条件。测试中第一章保留首领房地板，其余章节按真实 SET 原点查询地面。该测试不包含出生点至入口的完整行程，也不测完整战斗、画面与音效。转板与闸门的计时和运动单独做了原码对照。碎地板、吊灯、铁处女及刀刃的运动和时序仍属原生近似。画框两侧的通行依据静态支撑面验证。两部电梯共用往返逻辑，尚未核实原版呼梯时长。钟表、锤子攻击、伤害细节、细胞破坏和扩散地板仍有缺失。第六号宝箱暂用通用姿态以避免误显示开关。


## 原始贴图复核

第三章的 `gimmick/cell0` 内 OPD 和 CSR 提供带数字的编辑器网格。运行时只采用其碰撞尺寸，另从 `arc/cell0_00..02.arc` 和 `arc/cell1_00..02.arc` 读取对应彩色 DDS。两组六张贴图的大小为 32、64、128 像素，按 2 倍采样映射到每个 16、32、64 像素的场景格。法线贴图未作为色彩图使用。执行 `python3 -B hazards/test_atlas.py "$data"` 可逐像素比较图集与原始彩色 DDS。

锤身来自 `gimmick/hammer/hummer00.dds` 第一层 DXT3，采用 SET 的悬挂坐标、父拉杆与攻击开关。当前摆动轨迹为原生近似。此动作不直接修改首领生命值。

## P27 联动、松开与触发顺序

P27 未改动既有火柱、轨道、闸门和翻转地板对照，原命令仍须通过。`hazards/test_rules.cpp`（由 `bash hazards/test.sh` 运行）在真实普通/困难 SET 与 HIT2 上补充：

- `+moveFloor` 所属开关第二次触发关闭后，开关完成 0.2 s 转动并在 12 帧后发送 522=0；轨道停在关闭广播到达的那一帧；同帧重复交互被 0.2 s+0.1 s 锁定拒绝。覆盖 `stage00_04`、`stage00_05`、`stage00_09` 的普通与困难共 6 组。
- 初始 ON（SET word2=1）拉杆的第一次触发实际输出关闭电平（522=0），第二次才恢复；`+light` 等状态子对象在开关完成动作的交付帧才切换，不在触碰帧提前切换。
- 实机 SET 的 `footSwitch` word1=0 为非自锁瞬时踏板：按下 6 帧后输出 1，离开 6 帧后输出 0，byte252 在松开完成后的空闲帧清除；`gates` 接触只在每个 tick 的采样末提交，两个席位同帧一离一留不会让踏板误松开。
- `paint.inc` 的踏板回落帧按同一状态机绘制。

仍靠估算或缺失的 SET 类型见 `hazards/COVERAGE.md`。

## P27 回归状态（2026-12-18）

原始函数对照：`fire_verify.py`、`gate_verify.py`、`rail_verify.py` 全部 PASS（见 `logs/original_after.log`）。本机机械与区域测试、`hazards/test.sh`、`hazards/test_locks.sh`、`machinery/test.sh`、`route/clear.sh host`、`party/shapes.sh`、`evidence/check26.py` 通过。全章现成录像 `campaign/tapes/s1,s8,s9,s10` 因 P26 旧的自锁踏板行为重录前提失败，详见 `logs/INTEGRATION.md` 与 `HANDOFF.md`；未修改这些输入或其它组文件。

## P27 R2（闸刀与掉落地板共用轨迹）

- `BladeDrive`（hazards/mechanisms.hpp）按原版 `sub_8239FCD8`、`sub_8239FF40`、`sub_823A03A8`、`sub_822D2870` 实现 `guillotine`：SET 字段为 extent、amplitude 度、period 秒（带符号）、初始 phase 弧度；相位 `phase += 2π/period/60`，按 `phase - trunc(phase/(2π))*2π` 归一，摆动 `angle=sin(phase)*rad(amplitude)`，端点 `pivot + extent*(sin(angle), cos(angle))`。`logs/R2/blade_verify.py` 6 组参数×181 帧对照 TU2 原函数通过（容差 0.01，standard sin 与原 sinf 多项式微小差）。period=0 的 SET 项做静态保护并记为未覆盖边界。
- `CrumbleDrive`（`footBreakFloor`）共用 bbrock00/01/02 action0 的 4×6 完好帧+6 tick 碎屑；支撑 24 tick 消失、30 tick 后隐藏、180 tick 重生沿用 P26 值；碎屑按玩家同款 0.235 重力步产生共用下落偏移。普通/困难帧边界测试在 `test_rules.cpp`。

## P27 R3（原函数判定：掉落地板、闸刀、天花板陷阱、多人承载）

- 修正 R2 类错配：`8239FCD8/8239FF40/823A03A8/823A0480` 属于 vtable `0x821e7080` 的 `furiko`（摆长表 `{96,160,224,288,224}`、命中方形半宽 12/25），`BladeDrive` 现用于 `furiko`；`guillotine` 使用 own vtable `0x821e7158` 的 `823A0A20`（SET 字段 word0 subtype/word4 长度/float8 振幅/float12 相位分数/float16 带符号周期）与 `823A0D68`（相位 2π/period、5° 交叉窗 `0x821d5fbc`）。`GuillotineDrive` 与 `BladeDrive` 由 `logs/R3/blade_verify.py` 对真实普通/困难 SET 参数、反向、相位边缘与周期 0 逐帧差分通过；`logs/R3/furiko_shape.py` 反解 823A0480 命中方形。
- `footBreakFloor`：`82391AD0` loader、`82391D58` 状态机按 516 接触消息计数 +256，动画每 tick 推进 `min(count,4)*0.25`，目标为 24 动画 tick × TU2 帧时长 `0x821d4848`（单席 97 tick、两席同帧 49 tick、四席 25 tick）；6 tick 碎屑后 state4 永久隐藏且无 180 tick 重生，重建 props 复位。`logs/R3/floor_verify.py` 用原 `82391AD0/82391D58/82392140/823D3330` 对单席/两席同帧/四席/八席/subtype2/间歇空隙/混合计数逐 tick 差分通过；`logs/R3/player_r3.cpp` 通过真实 `Play`/`Coop` 玩家更新在 stage4/8 普通困难单席与两席同帧验证。
- `ceilingEgypt/ceilingGuillotine/ceilingPocky`：实现共享 `8239D2B8` 状态机及 `8239D640` 消息处理（subtype1 按 SET float4 延迟自动循环；subtype0 +ceilingEgypt 开关 521/522=on 武装单次，关电平忽略），使用原常量 g=800、回弹 0.5、保持 1.5s、回收 80、后等 1.0s；`logs/R3/ceiling_verify.py` 与原函数逐 tick 差分通过（8 组真实/边缘参数）。命中盒宽度与伤害 raw 仍沿用端口既有值（见限制）。
- 移动平台多人：`logs/R3/player_r3.cpp` 在 stage5/8/9/10 普通困难验证两席同帧乘客逐 tick 跟随，及 seat1 失活（hp=0/掉线模拟）后的释放与 seat0 继续承载。
- R3 回归：hazards/test.sh、test_locks、machinery、shapes、check26、fire/gate/rail 原版对照与三个 R3 差分脚本全 PASS；十带 8/10（s4/s6 由上述原函数修正触发首分歧，见 `logs/R3/REPORT.md`），route hard 段因同源 furiko 修正失败（未改 campaign/route 原件）。


## P27 R4（原函数几何修正与全程新输入）

- furiko：`logs/R4/furiko_verify.py` 复核 `8239FCD8/8239FF40/823A03A8/823A0480` 真实 s4 @594,2000 端点/方形（半宽12/25），证明 s4 旧带 tick230 扣血是原版命中（旧带依赖 R2 近似）。
- guillotine：`823A1690` 的 3 个轴对齐命中盒（主半宽10中心 pivot+R(0,len+36)，侧半宽5中心 pivot+R(∓18,len+32)）已反解并接入 `GuillotineDrive::boxes`/`strikes`，`logs/R4/guil_verify.py` 原函数差分 PASS。
- ceiling*：loader `8239CF58` `+268=SET y+anchor`（Egypt 32/Guillotine 40/Pocky 0）与 `8239DF68/8239ECD8/8239F308` 精确盒已接入 `CeilingDrive::box`/`bladeEnd`；`logs/R4/ceiling_shape.py` 18 真实对象×3偏移差分 PASS；R3 释放状态机 `logs/R4/ceiling_verify.log` PASS；伤害 raw 缺 0x828F7B08 数据页仍为限制。
- 全程回归/首差/新带：`logs/R4/REPORT.md`；十带新带 `logs/R4/verified/s1..s10.rle` 10/10；第一章困难 `logs/R4/hard_entry.rle`/`hard_clear.rle` 经 `logs/R4/clear_hard.log` 全项 PASS。

## P27 R6（原版 Rock / +SearchLight 画面、时序、遮挡与软锁）

- Rock：`Kind::Rock` 解析 SET word0 方向/word4*0.1s 周期/word8 计数；`resolve`
  每逻辑 tick 生成 `RockShot`，0.2s 出生延迟后水平加速（上限400 px/s，原加速
  常量页 0x829006d4 缺失按100px/s²）并 25s/越界回收；`paint.inc` 用 mechanisms
  id85（原 `paobj/p_paobj0.opd` action0）绘制；`rockHits` 判定按原 opaque 边框
  [-8,7]×[-25,0]。`hazards/test_rules.cpp` 覆盖普通/困难周期与命中，`test_paint.cpp`
  覆盖绘制调用。RC4 在 runtime `updateProps` 每步按弹体位置和玩家姿态判定一次伤害。
- +SearchLight：`start` 按 word0==1 初始点亮；`resolve` 用真实地形向上扫描首个
  wall/solid 得 `beamLength` 作遮挡；`paint.inc` 画 id86 火花、激活时 id88 旋转花
  与 id89 原 `hd_search00_00.dds` 光柱三角顶点（半宽/高 0.36，bias .88）。
- 原素材由 `hazards/export_props.py` 加入 mechanisms id85..90；`private/assets`
  未在本轮改写，合并打包前需重跑 exporter/import（见 INTEGRATION R6）。
- 证据：`logs/R6/REPORT.md`、`logs/R6/visual.log`、`logs/R6/out/`、
  `logs/R6/softlock.log`（180 次合法输入 0 失败）、`logs/R6/soft_inputs/`。

## P27 R5（MVP 画面修复，2026-12-18）

- 类型 6 宝箱：对照原 `sub_823A87A0`（类型 0/6 动作 0，其他动作 4）与
  `0x821D57B8` 色行增量表 `[0,0,1,2,3,4,0]`，`Mechanisms::chestBank` 返回
  `[0,1,2,3,4,5,0]`；困难/后期类型 6 不再被 clamp 成紫色 bank5，显示木箱 bank0。
- `paint.inc`：`SwingBlade` 闸刀刀头沿链射线旋转并从顶边锚定，对齐 `823A1690`
  三盒；`rotated()` 修正 `scale` 的 X 轴与预乘 opacity；`Rotor` 补 `rotatd`
  动作 3 中心轴 id83。`+ceiling*` 等竖直陷阱绘制保持原锚定。
- 证据：`logs/R5/REPORT.md`、`logs/R5/out/{chest,guillotine}_before_after.png`
  （离屏软件合图，非设备抓屏）、`logs/R5/rhythm_report.log`、
  `logs/R5/rhythm_hard_report.log`、`logs/R5/full_campaign.log`。
- 仍缺：Rock、`+SearchLight` 扫描状态、searchSwitch/diffusionFloor/piano/viscera
  等未解析 SET（COVERAGE 表）；未做真机/六人无线（分工禁止）。
