# 角色图集与攻击窗口

在 native22 目录运行以下命令。data 指向原包 game-data/data，DLC 指向含 AddCharacter 子目录的 00000002。省略 DLC 时只生成基础角色。导入器始终保留 Soma 原有图集和攻击路径。

```sh
python3 -B cast/export.py "$data" "$PWD/private/assets" "$DLC"
cast/test.sh "$data" "$DLC"
```

导出器生成 private/assets/castN.png、同名 txt 及 private/blades.inc。测试脚本将所有生成物隔离到 cast/private，只在本地校验。不要打包该目录。每次更换数据集都须重新导出并编译。

|索引|角色|
|---|---|
|0–5|Soma、Alucard、Jonathan、Shanoa、Charlotte、AxeArmor|
|6–11|Julius、Yoko、Richter、Maria、Simon、Fuma|

包含 cast/cast.hpp 后可用 cast22::count 获取角色数，用 sheet(index) 解析资源名，索引越界返回空指针。进入动作后，绘制使用 age(index,action,tick)，时钟从 0 开始计数。攻击时使用原始 tick 查询 blade 和 blade2，任意一个矩形命中即视作一次接触，不能叠加伤害。无效窗口返回零宽矩形。角色朝右时矩形相对脚底，朝左时横坐标改为 -x-w。攻击在 tick 达到 duration 时结束。Soma 的 duration 固定 29，继续走既有判定。其余角色的非攻击动作时长查询返回 0。

导入器将每名新增角色的 12 个动作映射至共享动作编号，攻击对应 114、116 和 118。按原 OPD 关键帧边界对齐身体与武器，跳过零时长帧。武器提前结束时移除武器层，身体提前结束时保留末帧直至武器结束。斧兵和 Yoko 的接触框取自身帧的附加区域，其他角色取武器 OPD 矩形。斧兵三个攻击动作复用同一前向斧击。

当前动作与武器挂点按角色预设，Maria 的飞鸟以角色相对位置合成。任意装备换装、独立投射物运动、特殊技能与原平台的逐步战斗一致性仍需验证。图集测试比较导入后的 RGBA 像素、偏移、尺寸、边界和时长。C++ 测试检查 3 种攻击时长、判定范围、向前可攻击性和索引越界处理。
