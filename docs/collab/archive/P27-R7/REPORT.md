# P27 R6 stage 报告（2026-12-19）

基线：分支 `p27/stage`，RC3 `c2964e6`。仅修改 `hazards/mechanisms.hpp`、
`hazards/devices.inc`、`hazards/paint.inc`、`hazards/export_props.py`、
`hazards/test_rules.cpp`、`hazards/test_paint.cpp`、文档与 `logs/`。
未改 `private/assets`、`app/runtime.hpp`、`campaign/*`、`route/*`、其他工作树；
未提交/未推送/未操作真机/未访问密钥。`logs/STATUS.md` 已记录接单与交付。

## 1. 首次复现（原素材/原程序入口）

R6 开始时，`stage00_04` 的 5 个 `Rock`（普通/困难各 5）在 SET 解析中被完全跳过，
生产画面无弹体；`stage00_07` 的 2 个 `+SearchLight`（原版 823BF7F8 loader）在
`paint.inc` 只以 `deviceSheet` id39 画 8x8 火花，且无视开关状态，无原版光柱与天花板
遮挡；footSwitch 到 +SearchLight 的交付时序没有测试断言。

### 1.1 Rock（823A3680 / 823A3858 / 82508B38 / 82509048）

- 原始表/程序证据（`logs/R6/rock_probe.py`、`logs/R6/rock_sim.py`，使用本地 TU2
  重编译函数 `sub_823A3680/sub_823A3858/sub_82508B38/sub_82509048`）：
  - 823A3680：word0 存为 ±1 方向；word4 作为整数乘 `0.1` 得触发周期秒
    （normal 50→5s、80→8s；hard 30→3s 且 3224 仍 5s）；word8=0 为无限弹体
    （byte276=1），否则计数；原点存 +256/+260。
  - 823A3858：周期倒计时归零时置 byte277 触发，下一更新 823A37E0 分配 488 字节
    “gimic” 并调 82508B38 构造弹体（原资源 `paobj/p_paobj0.opd` action0，12 帧、
    每帧 7 tick 共 84 tick；opaque 边框相对原点 x[-8,6]、y[-25,0]）。
  - 82508B38/82509048：弹体初始 +44/+48 为位置，+52=±21 方向、+56=21；
    +356 生命计时上限 25s（823... 0x821bd494）；状态 0 约 0.2s 出生延迟、
    状态 1 预热、状态 2 水平加速，速度上限 400 px/s（0x821eb7e0）。原状态机在
    0x829006d4 读取的加速度常量页在本地提取镜像中为全 0（现有已知缺页），
    因此生产加速采用 100 px/s²（上限 400、20 tick 后启动），并在限制中标注。
- 修复（共用逻辑，无逐章特判）：`Kind::Rock` 解析 SET 字段；`advance` 每逻辑 tick
  按周期生成 `RockShot` 并按原 25s/地图越界回收；`rockHits()` 按原 paobj 各帧
  opaque 并集 [-8,7]×[-25,0] 与玩家盒判定；`paint.inc` 用 `mechanisms` 图集新 id85
  （原 OPD/CSR/COL 导入）绘制 action0 动画，随方向镜像。
- 跨组接线：`app/runtime.hpp` 不在 R6 可写范围，未接线 `rockHits` 到
  `updateProps` 伤害流程（见 INTEGRATION R6；现仅生成/绘制/API 与单测；生产
  旧带不受弹体伤害影响，campaign 10/10 通过）。未用附带伤害的 `strikes` 临时接线，
  因为那会在 spawner 400px 内误触发且曾令 s6 旧带偏移（已移除并记录于本日志）。

### 1.2 +SearchLight（823BF7F8 / 823C00B0 / 823C1728 / 823C0870）

- 823BF7F8：word0==1 → byte232=1（初始点亮），word0==-1 → 0（初始熄灭）；
  调 82377178(x,y,64) 得天花/地面探针点，写 +276/+280 与 +404/+412；
  构造函数 823BFC10 加载原贴图 `data/gimmick/search00/hd_search00_00.dds`
  （96x1280 竖直柔光柱）和 `hd_search00_01.dds`（128x128 圆环光晕）以及
  `p_hd_search00.opd`（3 组 8/24/32px 发射器/旋转花）。
- 823C00B0 状态 0 加载→状态 1 等待→状态 2 运行 823C1728+823C01C0；原版 25s/
  周期/开关交付继承我们现有 `signalChild`（footSwitch 6 tick 电平交付）与 `start`。
  原扫描/命中/事件 537（823C1728 6 索引扫描与 823C01C0 大段实体/光照逻辑）未完整
  移植，列入限制。
- 修复：`+SearchLight` 初始 `start` 按 word0；`resolve` 每 tick 用真实地形向上
  扫描首个 wall/solid 得到 `beamLength`（遮挡，stage00_07 x1344：y1807 实心，
  开放顶 y1808，fixture y1952 → 144px）；`paint.inc` 用 `mechanisms` 新 id86/88
  画发射器火花/旋转花，激活时以 id89 原光柱纹理生成向上圆锥三角顶点
  （斜率半宽/高=0.36，bias 0.88），仅在 `start>=0` 绘制；id90 光柱环纹理已随导入
  导出但当前未绘制（原版截图没有明确环，避免暗环遮盖）。

## 2. 生产绘制顶点、同镜头前后对照与判定误差

- 顶点捕获：`logs/R6/capture.cpp` 真正包含生产 `hazards/paint.inc`（after）与
  HEAD `hazards/paint.inc`（before，`logs/R6/before_paint.inc`），编译
  `capture_before/capture_after`，模拟 Renderer 的 blit/actor 公式调用
  `machinery(p)` 输出顶点到 `logs/R6/verts/`；`logs/R6/rasterize.py` 用原生成图集
  （`logs/R6/assets/mechanisms.*` 由原素材重新导出，`private/assets/devices23.*`）
  与原章节 bg/fg 做确定性软件合成（**非设备 GLES 抓屏**）。
- 同位置多帧前后图：
  - `logs/R6/out/search_multiframe_before_after.png`：stage00_07 x1344，镜头
    (1024,1750)，tick 7/13/19（footSwitch press 后激活交付 tick7 起）；上排旧、
    下排新；逐帧改变像素 60516/60498/60507，全部新光柱 bbox (816,195)-(1103,605)
    （1920x1080 软件合成坐标）。
  - `logs/R6/out/rock_multiframe_before_after.png`：stage00_04 镜头 (1300,2460)，
    tick 305/340/360（第一波 Rock 弹体从 x1648 向左）；下排新出现原 paobj 紫色火焰，
    逐帧改变 1152/1242/1242 px；上排旧无绘制。
- 数值核对（`logs/R6/visual.log`）：
  - 生产光柱三角顶点：top_left=(1292.16,1808.00)，top_right=(1395.84,1808.00)，
    apex=(1344.00,1952.00)，height=144.00，halfwidth=51.84，slope=0.360，
    bias=0.88；与原版参考帧截图（`logs/R5/inspect/p26_cone.png`，同镜头光柱拟合
    总宽/高斜率 0.717）对比：生产总斜率 0.720，误差 0.003。
  - 遮挡：地形扫描得 144px，光柱顶点顶 y=1808 与实心边界一致；新帧改变像素
    60516 中 60231 在期望圆锥内，285 在锥外为 apex 处旋转发射器花。
  - Rock 判定：原 paobj action0 12 帧 opaque 并集 [-8,6]×[-25,0]，生产判定盒
    [-8,7]×[-25,0]，最大边缘误差 1px；动作中按 age%84 取帧绘制。
- 原版函数/同一调用检查：`logs/R6/rock_probe.py`、`rock_sim.py`、
  `search_probe.py` 输出见本报告 1.1/1.2；`logs/R6/search_probe.py` 证明 loader
  初始 flag 与探针坐标字段。

## 3. 自由路线合法输入软锁检查

- `logs/R6/softlock.cpp`：只用 `ch1::read` 允许的合法按钮掩码（方向/跳/攻击/
  冲刺/交互/技能），对 10 章现有完整通关带（`campaign/tapes/s1..s10.rle`）在
  20%/50%/80% 三个检查点分别做：
  - `turnback45`：连续 45 tick 反向/折返导航（反转水平输入）；
  - `earlyjump`：提前起跳 2 tick；
  - `latejump12`：将下一段原始跳跃延后 12 tick；
  - `idle20`：插入 20 tick 迟到/停顿后继续原输入；
  - `mistrigger`：在检查点附近误触交互 2 tick。
  每章另有 3 个种子（2400 tick）的随机合法漫游（含跳/冲刺/攻击/交互/技能），
  之后统一做 480 tick 恢复探测（左右/跳/冲刺/攻击/交互/技能）。
- 尝试总数：**180 次**（10 章 × (3 检查点×5 扰动 + 3 漫游)）。
- 结果：**失败 0**；66 次原通关带在扰动后仍正常结算，114 次未结算但恢复探测可移动
  且未冻结/死亡，0 次死亡/异常/NaN/卡死。全部逐次结果见 `logs/R6/softlock.log`，
  180 份合法输入带保存在 `logs/R6/soft_inputs/`（s##_c#_*.rle / s##_wander#.rle）。
- 未覆盖：未穷举所有按键组合/全部房间路线；恢复探测判据为位置>24px 或换房/状态
  变化，不等价于最优通关可达性。

## 4. 回归（全部在本机当前源码重跑）

```sh
cd <本地路径>
bash hazards/test.sh                 # PASS（新增 rock/searchlight 规则与 paint 顶点断言）
bash hazards/test_locks.sh           # PASS 22 layouts/18 locks
bash machinery/test.sh               # PASS 21 actions
bash party/shapes.sh                 # PASS
bash campaign/check.sh               # pass=10 ticks=112458 replay=2 viewChecks=1800
STAGE=$PWD/private/assets bash route/clear.sh host   # 普通 clear10099/困难10145，60/90Hz 一致
python3 -B logs/R4/furiko_verify.py  # PASS
python3 -B logs/R4/guil_verify.py    # PASS
python3 -B logs/R4/ceiling_shape.py  # PASS
./logs/R6/softlock logs/R6/softlock.log  # TOTAL attempts=180 failures=0
python3 -B logs/R6/visual.py         # 前后对照图+visual.log
```
日志：`logs/R6/{hazards_after,full_campaign,full_route,locks,machinery,shapes,furiko_verify,guil_verify,ceiling_shape,visual,softlock}.log`。
与 HEAD 同源码基线 `logs/R6/base_campaign.log` 对比：仅 digest 变化（新 rocks/beam
状态字段），其余 stage 统计一致；campaign 10/10 通过。R5 旧日志中 stage3 统计与
当前 RC3 基线本就不同（非 R6 改动；见 base_campaign 对比）。

## 5. 限制与下一步

1. `Rock`：原 0x829006d4 加速度页缺失，采用 100 px/s²/上限400；未模拟原 82508B38
   状态 3/4 撞击粒子与音频；未把 `rockHits` 接入 `app/runtime.hpp` 伤害流程；
   需总工按 INTEGRATION R6 接线或确认视觉优先。
2. `+SearchLight`：光柱/发射器/初始状态/footSwitch 交付/地形遮挡已实现；原
   823C1728 的 6 索引扫描与 823C01C0 的实体/事件 537/光照逻辑未完整移植；
   id90 圆环纹理已导出未绘制；未验证真机 GLES 过滤/混合像素级差异。
3. 新美术在 `hazards/export_props.py`（mechanisms id85..90）；`private/assets`
   不在 R6 可写范围，未改现有构建缓存，总工合并后需重跑 `import.sh` 或
   `python3 -B hazards/export_props.py "$SRC" "$PWD/private/assets"` 再打包。
4. `props.digest()` R6 新增字段，联机须同版本（见 INTEGRATION）。
5. 真机/六人无线未验证（分工禁止）。
