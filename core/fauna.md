# 共用敌人资源导入

在 native22 下使用本地游戏数据。首个命令只生成关卡索引，完整打包时由 import.sh 负责导入关卡贴图。

```sh
mkdir -p private/assets
python3 -B core/worlds.py "$data" "$dlc" "$PWD/private/assets" index
python3 -B core/fauna.py "$data" "$PWD/private/assets" "$dlc"
```

data 指向游戏的 game-data/data，dlc 指向扩展包的 00000002。所需源码包括 actors、combat.py 与 cast/check_atlas.py。脚本按 private/worlds.json 的敌人名称取并集，读取原版及各扩展的 EnemyParam 表，并按名称生成 private/species.inc 和 unit_ 图集。角色图与敌人图无构建顺序依赖。

本地 11 个场景索引包含 94 个不同敌人键。旧路径保留 14 个，本导入器新增 68 个，其中 62 个直接使用 OPD 序列，6 个按 JNT2 重建身体并离线生成姿态。图集含 418 条帧记录、3375 个原时序步。所有帧均有非透明像素，生成 PNG 后再读回并核对原始合成帧的 RGBA、位置、时长、长宽和边缘留白。重复从空输出目录导入，136 份 unit_ 文件及 species.inc 均逐字节相同。

## 已核对的异常格式

- succ 的 COL 头部标记为 6，实际 BGR 通道均为 8 的倍数，第四通道全零。先验证整表，再把通道右移 3 位送入五位调色板解码。其他表按实际范围分辨五位和六位。
- 有些 OPD 的首段只画子弹或幼体。动作表显式指定身体片段。DLL_FCaltair 在 DLL_FCnomi 第 3 段，红骷髅和普通骷髅共用资源并使用不同动作。
- ent、dula00、frdm、sedm、thdm 和 final 使用 JNT2。只按父关节指向求支点，节点保留自身角度。读取额外挂点表以定位翼魔的翅膀和无头骑士的手持首级。final 使用独立早期 OPD 帧表格式。
- 每个骨骼关键帧内部按最多 5 步间隔求值，保留关键帧边界和总时长，最近邻合成到像素图集。终极卫兵使用原版持剑静立动作，图集去重后只有一张身体图。

## 覆盖边界

图集只提供每个敌人的一条共用显示动作、首帧可见边界、基础生命与力量。身体碰撞、受击硬直、投射物与独有 AI 仍需分别核实。白龙等分段敌人当前显示原版头部，身体链条尚未求值。导入数量不能推断关卡可通关或联机同步正确。

未放入共用导入器的 12 个键为 DLL_FcDraPet、DLL_FcDracula、DLL_PsBeel、DLL_Region、DLL_Ryukotsu、asyu、brau、death、last、puppet、syoku 和 x1dr00。其中 syoku 缺少可确认的源映射，其余为独立首领或特殊组件。没有为这些条目填入其他敌人图像。
