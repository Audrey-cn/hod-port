# P19b 首章 HUD

在本目录把 `DATA` 指向用户本地 `HoD/game-data/data`。`export_hud.py` 只读本机用户提供的 DDS、OPD、CSR 和 COL，依赖 Python 3 及 Pillow。离线验证另用 NumPy 与 C++17。

```sh
python3 -B export_hud.py "$DATA" private
python3 -B verify.py private/hud19.png ../../device/t17close.png ../private/first.png
```

原生程序使用单张 768×512 的 `hud19.png`，由 `hud=tex("hud19",true)` 上传。包含 `hud.inc` 时放在 Renderer 的成员定义中，替换旧版 status。保留暂停、重试分支和现有触控逻辑。完整常规 HUD 为同纹理 20 个四边形，沿用 Canvas 的预乘 alpha 和批量提交。

| 部件 | 用户本地资源 | 复原方式 |
| --- | --- | --- |
| 左侧骨架与量表 | menu/ui_hpgage0.dds | 大端 A1R5G5B5，原尺寸 496×192 |
| 人像 | menu/g_face00.dds | 大端 ARGB，144×144 |
| 骷髅覆盖层 | menu/ui_hpgage10.dds | 大端 ARGB，176×128 |
| HP 和 MP 字形 | opd/surface 下的 p_hd_hpfont0.opd、f_hd_hpfont0.csr、c_hd_hpfont0.col | OPD 读出 0 至 9 的 16×24 字形，4 位索引，6 位通道调色板 |
| 计时器金框、钟表、大小数字及标点 | menu/game_ui0.dds | DXT3 按 16 位交换字节序，原始贴图逐区域绘制 |
| 动态量条 | 原金框的两处 208×12 槽位 | 程序渐变近似原有红色 HP 和绿色 MP，按现有最大值 303 和 100 调整长度 |

左侧层按原机对照采用半像素定位和轻微色调补偿。原图集保留解码后的源色。计时器用现有逻辑的 60 Hz 步进。原版全屏泛光和低血量状态特效没有在此单独重建。代码没有将状态切片或参考截图作为纹理使用。

`check.cpp` 在宿主端直接包含运行时的 `hud.inc`，遍历从 0 到 108000 的逻辑计时，检查源矩形边界，再输出第 767 个 tick 的几何数据。此时剩余时间为 29 分 47 秒 21，生命 303、魔力 100，和 `t17close.png` 的状态相同。`verify.py` 仅在内存中用该图集双线性采样，按预乘 alpha 合成后对比色彩，NCC 与每通道绝对误差见 `verify.log`。左上区域统计不透明度超过 95% 的像素，计时器包括完整矩形。初版 `first.png` 的计时器处于另一时刻，旧版该项仅供定位参考。此检查不替代 Android 真机合成验证。
