# P27 R5 stage 报告（2026-12-18）

基线与接单：branch `p27/stage`，commit `91d1f94`。只修改
`hazards/mechanisms.hpp`、`hazards/paint.inc`、`hazards/test_rules.cpp`；
未改 `campaign/tapes`、`route`、其他工作树、渲染其它组模块；未访问密钥、
未操作真机、未提交推送。`logs/STATUS.md` 已记录 R5 接单、首次复现、交付。

## 1. 首次复现与修复（原函数 / 原素材）

### 1.1 困难/后期类型 6 宝箱错用紫色外形（玩家可见）

- 原程序 `sub_823A87A0`：`word0==0 || word0==6` 采用时间线动作 0（默认调色行 0），
  其他类型采用动作 4（默认调色行 1）；初始色行查表为
  `0x821D57B8 + 2*type`。本地 TU2 镜像（`logs/R2/tu2_image.bin`）读出
  `00 06 00 05 01 05 02 05 03 05 04 05 00 06`，即类型 0..6 的增量
  `0,0,1,2,3,4,0`，叠加默认行得到色行 `[0,1,2,3,4,5,0]`。
- 原 `hazards/paint.inc` 将类型 6 `clamp` 到 bank 5（紫/华丽箱）；困难第一章
  `treasureBox` 把普通 3 个类型 0 换成类型 6，实际显示错成紫色箱；第五/七章
  普通与困难也含类型 6 箱。
- 修复：`Mechanisms::chestBank(type)`（0/6→0，其余 clamp 0..5）供 `paint.inc`
  统一使用；`hazards/test_rules.cpp` 增加 0..6 断言。
- 前后对照：`logs/R5/out/chest_before_after.png`（同视角世界 640x360 离屏合图，
  底图 stage00_00 hard 真坐标箱 (2158,2272)；左=旧 bank5，右=新 bank0 木箱），
  `logs/R5/visual.log`：改变像素 5832，原表字节验证 PASS。

### 1.2 闸刀（guillotine）刀头不旋转且与 823A1690 命中盒错位

- 原 `paint.inc` 在 `SwingBlade` 把 `gilotine/gilotin00_01`（48x48，顶部吊杆、
  下部横刃）用 `actor()` 以底边原点竖直画在链末端 `endpoint=len`；而 R4 接入的
  原函数 `823A1690` 三盒中心是 `pivot+R(0,len+32/36)` 且随 `823A0D68` 摆角旋转。
  竖直 sprite 与命中盒在真实 stage07 参数下完全不重叠（离屏统计 0/2040 像素）。
- 修复：`paint.inc` 对 `SwingBlade` 将链条沿射线延伸到刀头吊点；
  `rotated(..., topAnchored=true)` 让 `gilotin00_01` 以顶边中心锚定、随链射线
  旋转（`r=atan2(pivot-endpoint)`，与 `823A1690` 盒方向一致）。`+ceiling*`
  /`ceilingGuillotine`/`ceilingPocky` 保持原竖直/底边锚定不变。
- 前后对照：`logs/R5/out/guillotine_before_after.png`（stage00_07 真实对象
  @1344,2020 双刀，tick=7 角度非零；红框为生产 `GuillotineDrive::boxes` 同值），
  `logs/R5/visual.log`：刀头 alpha 像素落在 823A1690 盒内 前 0/2040（0.0%）
  → 后 1151/2043（56.3%）。命中逻辑未改，既有回放/摘要不受影响。

### 1.3 `rotated()` 缩放只作用于纵轴、透明度未预乘

- 原 `rotated`：`dx=(f->dx+u)*scale*dir, dy=(f->dy+v)*scale` 的 `dx` 漏乘
  `scale`，火焰柱 plume（`s.scale` 由 1 收缩到 0.1，`pillar.hpp`）横向不收窄；
  且顶点色 `{1,1,1,opacity}` 只缩 alpha 不缩预乘 RGB，`opacity<1` 的火焰/旋转
  精灵会偏亮（renderer 混合为 ONE, ONE_MINUS_SRC_ALPHA，贴图上传已预乘）。
- 修复：`dx=(ox+u)*scale*dir, dy=(oy+v)*scale`；`bias={opacity,opacity,opacity,
  opacity}`；剔除半径乘 `scale`。`topAnchored` 可选参数只给 1.2 刀头使用。
  这是几何/代数修正，`logs/R5/check_paint.cpp` 与 `clang++ -fsyntax-only` 通过；
  火焰在第五/七章（`+firePillar` 等）可见。

### 1.4 旋转刀（rotateNeedle）缺中心轴

- 原素材 `rotatd/p_rotatd.opd` 的 4 个动作全部已导入 `mechanisms` 图集为 80..83，
  但 `paint.inc` `Kind::Rotor` 只画 3 个臂动作，动作 3（中心轴 21x12）从未绘制。
- 修复：`Rotor` 在臂循环后以当前角度补画 id 83 中心轴（`mechanisms` 本地原图，
  未改导入图集/素材）。

## 2. 合法按键节奏复测

所有变体只含真实按键掩码（方向/跳/攻击/技能/冲刺/交互），无位置写入、注入伤害、
传送、踩空板或旧带修改；均由 `ch1::advance` 推进并经完整通关审计。

### 第五、七章（stage index 4/6；`logs/R5/rhythm_report.log`）

- 基线未改旧带：`campaign/tapes/s4.rle` clear=5548 hp=193；
  `campaign/tapes/s6.rle` clear=12077 hp=239（总工新带，kill=12028）。
- 第五章变体（`logs/R5/rhythm/`，均由 `logs/R5/rhythm_gen` 从
  `campaign/tapes/s4.nav.rle` 真实按键生成）：`s4_wait3` clear6262、
  `s4_dist6` clear6682、`s4_roll91_7` clear5252、`s4_roll150_7` clear5380，
  4/4 PASS（`logs/R5/replay` 双重回放一致）。
- 第七章变体：`s6_wait3` clear12077（digest 随节奏变化）、`s6_evade1` clear12105、
  `s6_roll91_7` clear12117、`s6_dist6` clear12185，4/4 PASS。
- `logs/R5/rhythm_gen.log` 记录全部候选生成（wait/dist/evade/roll/combat）；
  另保留旧 `logs/R4/verified/s6.rle` 在当前合并基线上 FAIL（no boss or clear）作为
  旧带反例，未改其文件；基线验收使用 `campaign/tapes/s6.rle`（clear=12077）。

### 困难第一章（`logs/R5/rhythm_hard_report.log`）

- 基线：`route/hard_entry.rle` + `route/hard_clear.rle`，entry tick4435 零伤、
  clear tick10145、120 hits/4 collapses、loot_mask=1114112、60/90Hz 摘要一致。
- 变体由 `logs/R4/fight_hard <period> <price>` 从同一 `hard_entry.rle` 生成，
  经 `route/clear.cpp` 同款 `logs/R4/clear_check` 审计：
  `hard_p95_2.2.rle` clear13005 hp111；`hard_p100_1.5.rle` clear10121 hp51；
  `hard_p130_2.0.rle` clear10365 hp3；`hard_p160_1.2.rle` clear10705 hp15。
  四份均 entry 零伤、120 hits/4 collapses、结算/冻结/重试/60+90Hz 一致 PASS；
  完整审计在 `logs/R5/rhythm/{baseline,p95_2.2,...}.audit.log`。

## 3. 全章与回归（命令与结果）

```sh
cd <本地路径>
export STAGE=$PWD/private/assets
bash hazards/test.sh                 # PASS 含 chest-banks 新断言（logs/R5/hazards_after.log）
bash hazards/test_locks.sh           # PASS 22 layouts/18 locks（logs/R5/locks_after.log）
bash machinery/test.sh               # PASS bridge/lift/sluice 21 frames（logs/R5/machinery_after.log）
bash party/shapes.sh                 # PASS（logs/R5/shapes_after.log）
bash campaign/check.sh               # pass=10 ticks=112444 replay=2 viewChecks=1800（logs/R5/full_campaign.log）
bash route/clear.sh host             # 普通 clear10099 + 困难 clear10145 PASS（logs/R5/full_route.log）
python3 -B logs/R4/furiko_verify.py  # PASS 原函数端点+方形（logs/R5/furiko_verify.log）
python3 -B logs/R4/guil_verify.py    # PASS 原函数三盒 12 组（logs/R5/guil_verify.log）
python3 -B logs/R4/ceiling_shape.py  # PASS 锚点+18*3 盒（logs/R5/ceiling_shape.log）
clang++ -std=c++20 -fsyntax-only -I. logs/R5/check_paint.cpp  # paint.inc 宿主桩语法检查 PASS
python3 -B logs/R5/offscreen.py      # 前后对照图+数值（logs/R5/visual.log）
python3 -B evidence/check26.py || true # 仅既有 campaign/tapes 哈希/P26 manifest 失配（logs/R5/check26.log，未改旧证据）
```

## 4. 限制与未验证项

- 离屏前后图为按 `app/render.hpp`/`paint.inc` 顶点/UV/预乘规则和本地原素材的
  Python 确定性软件合成（1x 世界→3x NEAREST），**不是设备 GLES 抓屏**；无真机/
  六人无线验证（分工禁止）。硬件过滤像素级差异未验证。
- 未改 `app/render.hpp`、`machinery`、`visibility`：本轮核对后未见需改项；
  `visibility/verify.py` 旧基线通过结果保留，未改动 map 图层。
- 仍属既有估算/缺失且本轮未改：Rock（第七/第四章等）、`+SearchLight` 扫描状态、
  `searchSwitch`/`diffusionFloor`/piano/viscera 等 COVERAGE 项；ceiling 伤害 raw
  数据页 0x828F7B08 仍缺。
- `logs/R5/rhythm/` 中除列出的验收变体外含其它候选生成文件（均 PASS）和
  `logs/R5/rhythm_gen.log` 轨迹；未覆盖所有按键节奏组合。

## 5. 下一步

1. 总工合并后可做一次真机画面抽查（困难第一章类型 6 木箱、第五/七章闸刀旋转与
   火焰淡出、rotateNeedle 中心轴），并保留前后截图。
2. 补剩余未解析 SET 的原函数/原素材（优先玩家可见的 Rock/`+SearchLight`）。
3. 保持 `logs/R4/verified/s6.rle` 反例只作历史证据，验收用总工新带 clear=12077。
