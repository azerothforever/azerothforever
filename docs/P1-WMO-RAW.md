# P1-V6：真实单 group WMO 原生装配

## 目标与边界

在 71619 Map 0 tile (32,48) 的 8 个真实 WMO 中先验证 108106、108121（均单 group、无液体、无内嵌 doodad）。P1-V5 已验证其 BSP 唯一三角形分别 730、826。暂不输出其余 WMO、不加入 M2 已装配目录、不宣称完整 tile 或服务端实际查询。拒绝损坏、未知或超出本阶段范围的结构，不以替代模型填补。

## 数据路径与格式

- 解析现代 MODF 的 direct FileDataID、UniqueId、位置与旋转、原始上下界、flags、DoodadSet、NameSet 和 scale。tile 范围限定 0..63，拒绝 destructible/global/未知 flags。对带 0x4 的记录使用 scale/1024，否则使用 1；原始 position 与 bounds 采用本项目既有 z,x,y 坐标转换，旋转不变；保持 UniqueId、16 位 NameSet；旧 dir_bin 使用 MOD_HAS_BOUND(4)，不设 MOD_M2。
- CASC 严格本地读取、验证 MOHD / GFID 唯一 base group，无 doodad 定义，MOGP 无 MLIQ、groupLiquid、MODR、skip flags。校验 MOVI、MOPY/MPY2、MOBN 节点与 MOBR 引用：节点固定 16 字节，子节点索引或 -1、引用区间不得越界、切面有限；仅导出 BSP 引用的唯一三角形，保留原始 WMO 顶点、三角形 winding。此阶段限 uint16 index，不做大模型拆分。
- VMAP048 按现有 TileAssembler 读取规范记录 rootID、group flags、group ID、原始 group bounds、liquid flags=0、GRP/INDX/VERT；INDX 写 16 位。GRP 单分支记录实际索引数（当前 assembler 不消费分支语义）。保留源索引顺序，不沿用 M2 的反转逻辑。
- `--wmo-output <directory>` 从真实 tile 导出上述两种满足约束的模型与真实实例到新建空 verification 子目录；其余 WMO 明确计数为未输出。实验产物与游戏资源不提交。

## 验收

1. CTest 2/2，包括真实布局的 synthetic MODF、bounds、scale、NameSet、重复 BSP 引用、损坏子索引与范围拒绝。旧 M2、地形测试不回归。
2. 对本地 71619 读取，两种真实 WMO 的三角形与 P1-V5 对照；独立校验 raw group、rootID、flags、replayed 三角形、顶点索引和 dir_bin 原始实例变换。Map.db2 加密尾部仍为独立状态。
3. 原生 vmap4_assembler 由 raw 生成 vmtree/vmtile/vmo；独立读回 WMO 原始 bounds/flags/NameSet/UniqueId、root/group，并确保资产集合一致。失败则记录原因不宣称成功。
4. 更新 docs/verification 与 DEVELOPMENT；后续增加多组、MLIQ、内嵌模型、完整图块与 runtime query，仍须分别实测。

参考：[固定 ForeverCore WMO 源文件](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/wmo.cpp)，本项目 src/tools/vmap4_extractor/wmo.cpp、src/common/Collision/Maps/TileAssembler.cpp。只适配其数据机制，不搬用现代 VMAP 轮廓或协议。

## 实际验收

两种单组 WMO 的 1,556 个真实 BSP 三角形已通过原生 VMAP 装配并确认顶点与三角索引一致；详见[实测记录](verification/P1-WMO-RAW.md)。
