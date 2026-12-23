# P1-V7A：真实单 group WMO 液体原生装配

## 目标

使用 P1-V5 已证据化的 root 108104（单 group，4,514 BSP 唯一三角形、MLIQ、无内嵌 doodad）。复用 P1-V6 的 MODF、几何、原生验证链路，加入真实 WMO 液体高度及 tile flags。保留旧干燥 WMO 验证，不提前输出剩余含内嵌 doodad 的 WMO。

## 数据格式与依赖

- P1-V5 MOHD root flags=5，按现有核心和参考核心的 0x4 直接 LiquidType 语义解析 groupLiquid；若 ID 为 1..20，采用两边已有的兼容映射（四种类别、海洋/室内标志），校验映射后 ID 存在于真实 LiquidType.db2（FileDataID 1371380）。暂拒绝 raw type=0、非 0x4 root 和未知液体布局，不猜测默认水域。
- MLIQ 固定 30 字节头：四个维度、三浮点 corner、材质。要求 xverts=xtiles+1 / yverts=ytiles+1，两个 tile 维度均正，乘积和字节数与实际 payload 严格相等，所有坐标/高度有限。每顶点 8 字节，原生 VMAP 仅消费后 4 字节 height；保留原始 tile flags、corner、material 和维度，不跨格式猜测其余字段。
- raw VMAP048 group liquid flags=3，geometry 后追加 LIQU header、有效 LiquidType、原始 30 字节 header、float 高度数组和 tile flags。原生 `WmoLiquid` 输出读取维度/坐标/type/高度/flags；不丢失被禁用 tile（低 4 位为 15）。
- 新 `--wmo-liquid-output` 只导出 root 108104 至空 verification 子目录；干燥样本 `--wmo-output` 不变。禁止安装到服务器或提交游戏数据。

## 验收

1. CTest 验证 synthetic MLIQ、维度不吻合、越界、无液体组、非零 ID 条件；原有 M2/WMO 干组不回归。
2. 实际客户端验证 root、groupLiquid ID、LiquidType/Material、维度、height 个数、启用 tile 个数与 BSP 几何。
3. 原生 assembler 装配；独立 verifier 读回 native VERT/TRIM 及 LIQU，跨过实际 MBIH 结构，核验所有真实液体类型、corner、维度、高度、tile flags 与 raw 一致。验证结束更新路线和实测文档，后续处理 WMO doodad set/multi-group。

参考本项目 `src/tools/vmap4_extractor/wmo.cpp` 与 `src/common/Collision/Maps/TileAssembler.cpp`、固定 [ForeverCore WMO](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/wmo.cpp)。不复制游戏客户端数据进 Git。

## 实际验收

108104 的 4,514 个 BSP 面和真实 MLIQ（20 高度、12 格 flags）已在原生 VMAP 中逐项读回；见[实测记录](verification/P1-WMO-LIQUID.md)。
