# Native 26 局域网 2 到 6 人房间

`Room` 是本项目的点对点 TCP 输入同步层。仅适用于同一可信网络上版本一致的原生客户端。它不连接原平台服务，不提供公网中继、账号、重连或加密认证。六位码用于减少误连，网络中可读到明文，请勿复用真实密码。开房设备监听 TCP 48224。加入只接受私有 IPv4、链路本地 IPv4 或环回地址。Mac 端额外校验房客的来源地址。

## 接入

游戏线程独占 `Room`、`Coop`、资源和所有界面操作。后台线程只负责连接、协议和输入队列。房主决定章节和难度，每位玩家独立选择角色装备。所有客户端验证配置、数据版本、SET 和 HIT2 校验值、初始状态摘要。版本不兼容时应更新 `room.cpp` 的 revision。

1. 在游戏逻辑线程调用 `start(Config)`，轮询 `state()`。房主 IP 可空，加入方提供房主的局域网 IPv4 地址。房主通过 Config.players 选择人数，默认 2 人。来宾自动接收。connected() 包含房主，capacity() 为目标人数。未满员时允许成员退出与补位，席号随之更新。满员后锁定名单，断线时全房退出。
2. 首次进入 Loading 时按 `stage()`、`hard()` 从设备资源载入 SET 和 HIT2，调用一次 `load(set,hit)`。地图数据不经网络传输。
3. Playing 时每个 60 Hz 时钟提交一次新输入。只有 `step(input)` 返回 true 时共享世界才推进。启动两帧使用中性输入。双人房直接交换输入，多人房由房主汇总每个席位的输入并广播同一组操作。等待另一端时持续采集输入，内部保留边沿，调用方避免重发同一次按键边沿。
4. 通过 `game()->player(slot())` 访问本席。所有席位共用同一份 `game()->world`，房间内不把任一设备的旧存档写进共享模拟。每 30 个逻辑帧对账一次，终态再交换摘要和回执。
5. 只有 State::Cleared 可以保存本席奖励。终态保留场景直至 `stop()`。任意退出、后台或重建房间使用 `stop()`，它会唤醒等待并回收网络线程，另一端可见关闭或超时。连接、常规收发超时为 6 秒，加载允许 30 秒，房主最长等候 120 秒。

## 本地核验

在 native26 工作目录执行。所有自动用例仅绑定 IPv4 环回，使用本机原始资源。测试输出和二进制置于 `lan/private/`。

- `bash lan/team.sh` 启动独立进程验证 2 至 6 席、房间补位、不同角色与操作、内容不符、中途断线及停发超时。指定零基章号可单独测试整局，例如 `bash lan/team.sh 3` 启动六个端，房主保持静止，第二席完成第四章并开箱。每端独立检查首领进战、击杀、金箱位置、六份个人奖品、每秒摘要与最终结果。可用 `TEAM_COUNT=4` 指定人数。执行 `bash lan/team.sh all` 复核六人普通 11 章和困难第一章。
- `TEAM_MODE=dual bash lan/team.sh 3` 同时要求末两席离开出生点，靠近对方后按 ↑ 和 R，验证双方配对与实际扣蓝。没有生命值、位置、伤害或时钟注入。
- `bash party/test.sh` 使用真实输入验证蓝箱、倒地、骷髅、复活和合体，在同进程与六个 TCP 进程中复核。
- `bash lan/check.sh` 启动不同进程，验证错码、错误协议、超长消息、三字节分段、内容错配、状态偏差、按键缓冲、断线和超时。22 个布阵的战斗测试使用测试专用站位和终结伤害加速，检查非房主触发首领、同帧双击、金箱、个人奖品和幂等结算。另链接 arm64 Android 28 测试程序。
- `bash lan/full.sh` 以实际出生点、原始装备和输入从开局走到金箱。覆盖 11 章普通与第 1 章困难。没有站位、血量或伤害注入。按键文件不包含前两帧自动中性输入。两个独立进程分别运行完整共享世界，逐项比对最终摘要及奖励。可传零基章号，例如 `bash lan/full.sh 3 10`。
- `LAN_PARTNER_TAPS=1 bash lan/full.sh` 让第二席在出生区周期性挥剑、跳跃。两端都发送操作，检查两席攻击计数与结算。
- `LAN_CLASSIC_GUEST=1 LAN_GUEST_DRIVER=1 bash lan/full.sh 3` 使用默认苍真的房主留在出生点，由第二席按专用输入完成第四章并开箱。
- `python3 -B lan/check_store.py` 在 Java 模拟存储中复核单机与局域网纪录、个人最佳和道具袋的隔离。
- `bash hazards/test_locks.sh` 验证两个布阵的敌锁、守卫和首领退场顺序。

`bash lan/adapt.sh` 根据普通章节导航录制及战斗控制器，重新生成双人房主用的按键文件。`bash lan/guest.sh` 为第四章房客独立导航、战斗和开箱生成按键文件。两者仅用真实 `Coop::advance` 推进。所有路线仍须通过上述完整网络测试。`LAN_ORIGINAL=1` 可强制测试原单人录制，双人时序和怪物目标不同，原录制可能无法通关。

## 手动互通

`bash lan/mac.sh host <对方IPv4> <六位码> 4 --route tapes/s3.lan.rle` 以 Mac 为房主驱动第四章。对方使用预设苍真，加入后保持空输入。

`bash lan/mac.sh join <房主IPv4> <六位码> 4 --route tapes/s3.guest.rle` 以 Mac 为房客驱动第四章。房主选第四章、普通、预设苍真，创建后保持空输入。

Mac 命令的章号从 1 起算，按键文件路径相对于 lan 目录。`--route` 使用对应章节的通关配装。`--input` 使用本席原有配装并读入按键文件，可搭配 `--hero 0..11`。省略二者时用 WASD、J、K、L、I、E 操作。B 或 E 互动和救援，W 加 R 发起合体，R 响应，Q 退出。手动客户端不再从进入大厅起累计 120 秒后退出。可用 --limit 秒数 指定总时长，测试脚本自行管理截止时间。

房主选择第四章普通、预设苍真、6 人，保持空输入。另一台 Mac 在 `native26` 目录执行 `LAN_PAIR=1 bash lan/guests.sh <房主IPv4> <六位码> 4`。五个进程依次加入，第一位来宾负责战斗，最后两位合体，其余两人静止。省略 `LAN_PAIR=1` 可单测第四章常规路线。若在一台 Mac 上复核，可另开终端先运行 `bash lan/mac.sh host 127.0.0.1 082714 4 --players 6`，加入命令使用相同环回地址和房间码。每个进程都有独立日志。



## P26 同步复验

使用两帧启动缓冲。客人最多可有三条已发送但尚未确认的输入，按顺序核验帧和摘要。房主始终等到所有席位输入齐备才广播。游戏时钟保留采样次序，每次绘制最多追三步。短暂停顿时边沿只提交一次。若连续积压超过 360 个采样，末尾的新按键边沿会合并，持续低带宽时输入延迟仍会升高。未实现预测、回滚或掉线托管。

- 执行 `bash lan/latency.sh`。六个独立进程通过环回代理比较串行开关、并行发送与一席停顿。延迟参数为单程毫秒，额外调度时间不固定。累计 241 步按首尾间 240 个间隔计速。
- `bash party/all.sh` 使用三组角色配对，分别在六个进程中检查三对同时合体。每一步的状态摘要都纳入最终轨迹值。
- `room timing` 的 gaps 为逻辑步请求没有输入可读的次数，empty_us 包括下一次调度前的时间。每个回合的网络耗时还包含其他席位准备输入的时间，不能当作纯网络延迟。终局要求所有席位交出相同摘要及回执。最后一次广播异常中断仍可能造成跨设备落盘不一致。

## P27 同步等待、逐席时点、故障回归与 R2 有界积压

### R1 修复与量测
- `lan/pace.hpp` 由 P26 的 360 尾部合并改为无损 run-length 样本队列：连续无 pressed 的相同样本压缩计数，带 pressed 边沿样本独立保存，重试只清一次边沿。P26 差异证据 `logs/p27-pace-before.log` vs `p27-pace-after.log`：600 样本 `applied=360 peak=359 strike_edges=1` → `applied=600 peak=599 strike_edges=2`。
- `lan/room.cpp/.hpp` 终局增加第三道 `Commit` 屏障（revision `0x1a0003`）；`Timing` 增加 `wakeUs/writeUs/readUs`、`seats[6]` 逐席到达/读取与可选 `Config::trace` 样本；profile 写入全部置于 mutex；`Group::gather` 并行 poll 逐席收完整 LN 帧（Keys 与终局屏障共用），`Group::broadcast` 并行非阻塞 poll 写所有链接；`Room::abort(reason)` 显式本地失败。
- 终局 Receipt 阶段中断：`logs/p27-terminal-before-receipt-s2c.log` 5/6 cleared+1 closed → `logs/p27-terminal-after-receipt-s2c.log` 0/6 cleared，摘要仍 `220e5d10c25c2069`。R2 复核 `r2-terminal-receipt-loss-s2c.log` 仍 0/6。
- 独立进程工具：`sync.py`（clean/stall 360ms/burst 180ms/partial 5-35-25ms 拆分/断线/慢链路 100ms 延迟）、`faultrelay.py`、`terminal.py`（六真实 `lan-mac` 第四章路线终局故障）、`mac.cpp` 新增 `LAN_PORT/LAN_TRACE` 与 `perf` 输出、`app/room.inc` 扩展 `room timing` 与房主 `room seat=N` 日志。旧 `evidence/check26.py` 离线核验 PASS。
- R1 慢链路同输入（target900，`SYNC_LATE=1` 800..855 按下/松开/再次按下）：无界 R1 `swings=3x6 digest=b763e74ca4d0da91 peak=359`；无损 R1 `swings=4x6 digest=c145ae29021fcfd3 peak=1205`；clean 摘要修复前后 `a7813c146d64a058`。

### R2 有界积压、过载处置与 128 上游边界
- `Pace` 固定 `capacity=120`（60Hz 下 2s）；`full()/room()`；满时 `push()` 返回 false、`rejected++`，不合并/覆盖。可恢复突发低于容量时逻辑时钟继续并按每绘制最多 3 步追帧；持续带宽不足达到容量时进入过载保持：暂停生成新逻辑样本并保持到积压完全排空后再恢复采样（不丢样本/边沿、不跳逻辑 tick、不改 30 步摘要校验）。
- `lan/sync.cpp`、`lan/mac.cpp` 实现同一过载保持策略并输出 `overload_events/overload_frames/overload_ms/rejected/pace_cap`。`pace_test expect` 覆盖直接越界显式拒绝（accept120/reject480/peak119）、门控 900 样本无丢边沿/四边沿与重试单边沿。
- `app/room.inc`：Pace 剩余容量 clamp `Clock::update`；满/保持/重放期间钉住 `clock19.last=now` 不累积墙钟；每绘制帧 `queue19.through(now)` 排空 UI 事件到无损 `pendingRoom` 转移日志（记录 down 变化或 pressed 边沿，上限 128，超限 `Room::abort("输入边沿积压超过128项上限")` 显式失败，不静默合并），恢复时按逻辑节拍重放。`room timing` 追加 `overload_events/overload_frames/overload_ms/pending_peak/pace_cap/rejected`。`saveRoom` 按完成键缓存合并 pouch payload，同完成重试不重复叠加奖励（`room commit ... retried=`）。
- 128 上游边界（`input_boundary_test.cpp`）：`Commands` 128 环不排空时 129 项把 press/release/press 压成单 pressed 位；每绘制帧排空保留 2 边沿与最终 down。`Commands` 单帧内超过 128 事件仍属公共 runtime 行为，见 `logs/INTEGRATION.md`/`HANDOFF.md`。
- 持续 100ms 广播延迟同输入（target900，`logs/r2-sync-slow.log`）：`peak_debt 1205→119`、`sample_age_p99_ms 19866→4618 max4663`、`overload_events=4 overload_frames=1114 overload_ms=18566 rejected=0`；`ticks=900 digest=c145ae29021fcfd3 swings=4x6` 不变。慢链路结束后（`r2-slow-recover.log`，前 300 Keys 100ms 延迟，target500）：摘要 `d39f125ca691d96d`、swings2×6、peak119、`drain_after_peak_ms≈1084`。
- 3×同输入六独立进程基准（`r2_bench.py`，target241）：基线/新代码摘要均 `a7813c146d64a058`、swings 2×6。常态基线 slowest60 中位 1003882us/P99 中位20762us/peak0/CPU 4.49% 单核；新 slowest60 中位1006500us/P99中位20695us/peak0/CPU4.27%。180ms 突发基线 slowest60 中位1166235us/P99中位26112us/peak10/drain中位101.6ms/CPU4.79%；新 slowest60中位1166962us/P99中位21980us(单次抖动至30169)/peak10/drain中位113.3ms/CPU4.75%。详见 `logs/r2-base-*.log`/`r2-new-*.log`。
- 对称 11ms 单程延迟逐席等待源（`logs/r2-waits.log`，宿主为共享机 load≈94，绝对数值受压；同负载对照基线→新）：host wake P99 60.7→43.8ms、guest wake P99 5.2–9.6→5.2–6.7ms、host write P99 1.84→0.66ms、guest wait P99 68–75→55–60ms、slowest60 1.125→1.044–1.050s、gaps 120–144→66–72；host逐席 arrival avg≈14.6–15.3ms/max53–61ms、sim P99≈0.5–1.7ms。瓶颈为往返延迟/流水线等待，并行写减少串行写阶段，不把绝对值换算手机。
- 终局故障：`commit_loss_s2c`/`c2s`（单席 Commit 断链）均 5/6 cleared+1 closed、摘要 `220e5d10c25c2069`（最后消息原子性限制，未消除）；`duplicate_commit_retry` 6/6 cleared（重复 Commit 不重放不重复结算）；`duplicate_receipt_retry` 0/6 cleared（跨屏障重复被拒，无部分提交）；`reward_fault_test` 重复 `settleShare` 不叠加，裸 `merged` 重试会叠加而 `saveRoom` payload 缓存防重。
- 本地 Mac 六席第四章基准（`LAN_TRACE=1`，`logs/r2-bench-*`）：2691 步/`220e5d10c25c2069`，五客45检查点一致；最终日志 slowest60_us=1069712、p99_tick=23968、display max=58634、sim max=4396、overload=0/rejected=0、逐席 arrival avg0.27–2.68ms/max36–90ms（较早同构建运行 slowest60=1008775/p99=20721/display max25444；本地桌面非隔离抖动范围）。Mac 环回不等同手机，未换算手机帧率。

### 回归命令（均从 p27-net）
```sh
python3 -B evidence/check26.py
cd lan
clang++ -std=c++20 -O2 -Wall -Wextra -Werror -ffp-contract=off pace_test.cpp -o private/pace_test && ./private/pace_test expect
clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off room.cpp sync.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/sync
python3 -B sync.py quick && python3 -B sync.py slow
clang++ -std=c++20 -O2 -Wall -Wextra -Werror -ffp-contract=off input_boundary_test.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/input_boundary_test && ./private/input_boundary_test
STAGE="$PWD/../private/assets" clang++ -std=c++20 -O2 -Wall -Wextra -Werror -ffp-contract=off reward_fault_test.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/reward_fault_test && STAGE="$PWD/../private/assets" ./private/reward_fault_test
python3 -B r2_bench.py r2-new private/sync normal 3 241
python3 -B r2_bench.py r2-new private/sync burst 3 241
python3 -B r2_waits.py
bash mac.sh build
python3 -B terminal.py commit_loss_s2c   # 以及 c2s/duplicate_commit_retry/duplicate_receipt_retry/receipt_loss_s2c
cd ..
bash lan/check.sh && bash lan/latency.sh && bash lan/team.sh && TEAM_MODE=dual bash lan/team.sh 3
bash party/test.sh && bash party/all.sh && bash lan/full.sh 3 && python3 -B lan/check_store.py
```
R2 所有上述回归均通过，日志在 `logs/r2-*.log`。

## P27 R3 断线一致性、结算恢复、Commands 与等待

### P0 断线停步一致
- 复现证据：`logs/r3-before-disconnect-split.log`（seat3 c2s Keys index100 断线，`SYNC_HZ=30,90,90,30,90,90`）：六席 `turns=97`，host/seat3 `tick=98`、其余四席 `tick=99`，与总工 `outputs/P27-R3/sync.log` 完全一致。根因：worker 失败立即把状态置 Closed，而 game thread 的 step 队列中可能仍有已确认的规范 batch；state 轮询与最后一步竞争导致子集少推进一 tick。
- 修复（`lan/room.cpp`）：Playing 中传输失败进入延迟发布 `pendingFailure`，game thread 通过 `step` 排空所有已交付 canonical batch 到 `lastDelivered` 后再发布 Closed/Failed；已 finishing/非 Playing 直接发布；若 game thread 停止调用 step（如超时测试/后台暂停），`state()` 在最后 step 超过 1s 后补发失败避免挂起。排空不再发送新请求/结算请求。修复后 `logs/r3-after-disconnect-split.log` 与 `logs/r3-sync-quick.log`：默认、`disconnect_skew`(30/90/90/30/90/90)、`disconnect_skew2`(60/60/60/30/60/60)、`disconnect_backlog`(s2c 15ms 积压+index100 断线) 全部六席同 tick=99、turns=97、reason 一致，保留原断言。

### 终局 Commit 单席断链的持久化恢复与幂等对账
- `lan/settlement.hpp`：两阶段持久化结算日志 `SettlementRecord/Ledger`（session/stage/hard/ticks/digest/members/claimed/awards + state none/prepared/committed/applied/aborted），`prepare` 在 world cleared 时写入，`markSettlementCommitted` 仅在第三道 Commit 屏障成功后写入 committed；mac/Android 奖励落盘路径 `applySettlementReward` 只能把 committed→applied 一次，重复调用返回 false。`lan/settle_recover.cpp` 离线重连对账：prepared + 同完成 committed/applied 记录 → applied 一次；无 committed 且全部参与者日志在场 → 安全 aborted；冲突 → aborted/no reward；部分参与者缺失 → pending（不假设分区时可判定）。`Room::Config::ledger` 指定每席持久化文件（`mac.cpp` 支持 `LAN_LEDGER`，`room.cpp` 支持 `HOD_LEDGER` 及 Android 默认 `/data/user/0/dev.audrey.hod.native19/files/hod-settlement.ledger`）。
- 实测（`logs/r3-terminal-commit-loss-s2c.log` 与 `c2s.log`）：断线瞬间仍 host/guest1..4 `cleared`、guest5 `closed` = **5/6**（不宣称网络分区时原子提交）；`ledger_recover instant loaded=6 prepared=1 applied=5` → `after_reconnect applied_now=1 already=5 pending=0 conflicts=0` → `recheck applied=6 new_applied=0 duplicate_applied=0`，摘要 `220e5d10c25c2069`。重复 Commit（`r3-terminal-duplicate-commit-retry.log`）6/6 cleared、applied=6、after_reconnect 0、recheck duplicate=0。Receipt 丢失（`r3-terminal-receipt-loss-s2c.log`）0/6 cleared，instant prepared=6 → after_reconnect aborted_now=6，applied=0。`reward_fault_test` 追加 `ledger_duplicate_blocked=1 ledger_reconcile_once=1`，与既有 `award_ok/duplicate_award_same_result/raw_merge_retry_duplicates` 并存。

### Commands 输入队列（`app/runtime.hpp`，R3 授权范围）
- 移除固定 128 环溢出合并：改用动态有序 transition vector；`push` 不再覆盖/合并。
- `through(deadline)` 每次最多返回一个已到时的状态转移（保持 `held`，按序），不再把同一 deadline 内 press/release/再按合并成单个 pressed 位。`logs/r3-input-boundary.log`：200 条 overflow 队列全部保留、两次 Strike 边沿顺序正确；同一 deadline 的 press/release/press 得到三次 distinct through、2 个 Strike 边沿；未来时间戳不提前消费。`app/room.inc` 过载冻结/重放路径仍每帧排空并写 128 上限 `pendingRoom`（超限 `Room::abort`）；`saveRoom` 现在先 `lobby.applySettlementReward()` 并在日志记录 `settle=` 状态与重复/未提交拒绝，保留 R2 payload 缓存防重复合并。

### 等待优化与物理下限
- `lan/sync.cpp`/`lan/mac.cpp`/`app/room.inc` 单次绘制追帧上限 3→6，只在已有积压时消费更多 canonical samples；干净/突发/慢链路摘要与边沿不变。R3 3×基准（`logs/r3-new-burst.log`）：180ms 突发 `drain_after_peak_ms` 中位 113.3→83.6ms、`max_blocked_ms` 270→233ms；`peak_debt=10`、摘要 `a7813c146d64a058`、swings 2×6 不变。
- `slowest60_us` 中位 1.163s（R2 1.166/1.167）无大幅改善是物理下限：60 个 60 Hz 间隔中 59 个正常间隔约 983ms + 1 个受 180ms 延迟注入后的间隔约 167ms ≈1.15s；delay=2 提供的传输提前量约 33ms。除非提高输入延迟（已验证 delay=4 会改变干净摘要 `a7813…→9954…`，破坏输入时序/路线）或预测远端输入，否则无法继续降低该窗口；本轮选择不破坏 60 Hz 与 2691/220e5 摘要，仅降低恢复/阻塞等待并如实报告下限。
- Mac 六席第四章基准（`LAN_TRACE=1`，`logs/r3-bench-*`）：2691/`220e5d10c25c2069`。仅 Mac 环回，非手机测量。

### 三轮六进程与回归
- 三轮（`logs/r3-party-test-{1,2,3}.log` 3350步/复活/合体、`r3-party-all-{1,2,3}.log` 九合体、`r3-full-s3-{1,2,3}.log` 2304/b87455ab + 两席奖励、`r3-team-dual-s3-{1,2,3}.log` 2691/`220e5d10c25c2069`/dual45=163/六份奖励）全部通过；慢链路 3×（`r3-new-slow.log`）均 `digest=c145ae29021fcfd3 swings=4x6 peak=119 ticks=900`；常态/突发 3×（`r3-new-normal.log`/`r3-new-burst.log`）；断线 4 种确定性输入在 `r3-sync-quick.log` 全部同 tick；`r3-lan-check.log`、`r3-lan-latency.log`、`r3-lan-team-quick.log`、`r3-pace-unit.log`、`r3-input-boundary.log`、`r3-reward-fault.log`、`r3-check-store.log`、`r3-check26.log` 通过。

## P27 R4 终局真实网络重连、私有背包与同步等待

### R4 重连协议与私有存储
- revision `0x1b0004`，新增 `Resume/ResumeAccept/ResumeReject` 帧。每席只读自己的 `LAN_LEDGER` 与 `LAN_STORE` 私有目录，严禁互读客户端文件；恢复通过真实 TCP 握手校验 code/revision/session/完整结算/席位，`Prepared` 席位需收到 `Committed/Applied` 证明后才落 `Committed`，game thread 先写本席真实背包并读回再 `applySettlementReward()` 写 `Applied`。
- `lan/settlement.hpp` 日志升 v2，增加未确认结果字段 `seat/score/opened/loot/earned`；桌面 `LAN_STORE` 的 `pouch/clear` 带完成键，崩溃后重试不重复合并奖励。
- 新脚本 `lan/recover.py`（默认 `commit_crash_s2c`）：真实第四章六席对局（host 广播 Commit 扣留 seat5，待其余 5/6 落盘后 `SIGKILL` seat5）→ 重启/重连六席 → 重复重连 → 改 session / 改 digest 错局拒绝；输出分区中/恢复后逐席 `ledger/applied/clear/pouch_total/award_count/pouch/earned`。

```sh
cd /Users/audrey/项目/hod-port/work/p27-net
clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off lan/room.cpp lan/mac.cpp base/stage.cpp topology/topology.cpp topology/floors.cpp actors/ambient.cpp boss/boss.cpp -o lan/private/lan-mac
cd lan
python3 -B recover.py commit_crash_s2c   # 约90s
python3 -B recover.py commit_loss_s2c
python3 -B sync.py quick && python3 -B sync.py slow
python3 -B r2_bench.py r4-base private/sync-r3 normal 3 241
python3 -B r2_bench.py r4-final private/sync normal 3 241
python3 -B r2_bench.py r4-final private/sync burst 3 241
python3 -B r2_bench.py r4-final private/sync slow 3 900
```

### R4 同步等待
- 显示帧预算追帧：保留 6 步下限，8ms 预算内最多 12 步；`Room::awaitInput` 在同帧突发积压 `3..32` 且非 sustained overload 时短等 canonical batch（单次≤1500us，每帧≤2500us），完整 120 积压慢链路不等待。摘要保持 `99d6b7289801f95`（clean）/`fbdff2eeb2812d18`（slow）。
- 同窗口 3 轮对照（`logs/r4-base-*` vs `logs/r4-new-*`）：爆发 `drain_after_peak_ms_med 81.4→48.7`、`slowest60 1166.6→1152.6ms`、`max_blocked 233→200ms`、`peak_debt 10→9`；常态 `p99_tick 25.5→20.7ms`、`CPU 5.54→5.10%`；慢链路摘要/峰值119不变。共享宿主波动存在，Mac 环回数据不换算手机。

## P27 R5 房主崩溃/两局旧账本与慢端119复查

```sh
cd /Users/audrey/项目/hod-port/work/p27-net/lan
clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off room.cpp mac.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/lan-mac
clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off room.cpp sync.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/sync
python3 -B recover.py commit_loss_c2s
python3 -B r5.py host_crash
python3 -B r5.py host_prepared
python3 -B r5.py consecutive
python3 -B sync.py slow
python3 -B r2_bench.py r5-final ./private/sync slow 3 900
```
- 账本为追加多记录日志（保留旧未领完成）；`clear` 为追加完成键历史 + `store/pending` 幂等意图；`r5.py` 三场景在 `logs/r5-*.log`。Java/native 接线补丁见 `logs/R5/`。

## P27 R6 慢端自适应同步与持久化加固

```sh
cd /Users/audrey/项目/hod-port/work/p27-net/lan
clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off room.cpp sync.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/sync
clang++ -std=c++20 -O3 -Wall -Wextra -Werror -ffp-contract=off room.cpp mac.cpp ../base/stage.cpp ../topology/topology.cpp ../topology/floors.cpp ../actors/ambient.cpp ../boss/boss.cpp -o private/lan-mac
python3 -B r2_bench.py r6-new private/sync slow 3 900
python3 -B sync.py quick && python3 -B sync.py slow
python3 -B r6.py multi3 && python3 -B r6.py crash_corrupt
python3 -B r5.py host_crash && python3 -B r5.py host_prepared && python3 -B r5.py consecutive
```
- `Pace::adaptiveThreshold=12`：正常/小突发保留原60Hz路径；持续积压时仅保留一个实时 lookahead 样本并在 tick 同帧补调度下一 turn，不丢/合输入、不预测、不跳 tick；`room.inc` 自适应期无损 transition journal 排空并记录 `room adaptive frames/holds/pending_peak`。
- `settlement.hpp` 容错多局日志 + 唯一 `.bak` 原始字节备份；`mac.cpp` `LAN_CRASH_AFTER_POUCH=1` 测试注入；`ledger_test.cpp`/`r6.py` 覆盖多局、写 pouch 后崩溃重启、残缺尾段不覆盖原件。Java 补丁在 `logs/R6/`。
