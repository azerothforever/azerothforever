# P1-C6 第三个开局图块有界碰撞预检

## 目标与范围

P1-C5 已完成第二个真实原生图块，8 个开局位置中的 2 个具有完整局部几何证据。优先继续 Map0(31,43)，该图块已存在经过验证的 MAPS 0004331.map。P1-C1 清点结果为 742 个直接 M2 / 122 个模型、2 个 WMO roots 110345/113862，合计 19 groups、506 declared definitions。当前阶段只读取并核验真实 COLLISION PLAN 与 WMO closure；不得以预检成功替代 raw/native 生成、完整世界覆盖或入场授权。

## 实施

1. 读取已核验的 71619 map inventory 中 exact Map0(31,43)，复用现有 object inventory 和 --collision-plan。分离独立 Python 行、模型/组/根/父项合计；读取字节 <=512MiB、单文件 <=128MiB、2048 definitions、bounded time/output，不导出任何资产。
2. 复用 verify_wmo_closure.closure，核对 MODS ranges、MODR references、retained groups、父项 set 的实际选择和 flags/scale、候选网格、wet/large/unsupported 等 blockers；第三图块可能有液体或结构差异，不臆测所有组为 dry。
3. verifier CLI 增加仅允许已验证第二/第三图块的显式选择，默认保持第二图块及原测试；核对 source 真实 manifest、拒绝非候选 tile、缺失或重复行。若 parser 或数据限制不满足，完整保留拒绝原因，不能放宽全局限制。
4. 若发现 shortfall，仅报告 actual/declared/selected 和集合闭合关系；不生成缺失 defs。仅在证据支持并另行详细设计 raw exporter/mixed liquid 时开始导出，不复用第二图块的精确豁免。所有源与派生模型留本地 ignored verification 文件夹。
5. 验证 P1-C5 既有结果不变，CASC C++、Python tests、style，记录第三图块实际 aggregate 和剩余阻塞。提交后直接正常推送 main。

## 验收

第三图块精确 source identity、WMO roots/groups 与独立 inventory 一致。实际引用、选中集合、可转换碰撞网格与 blockers 逐项可追溯；以真实结果决定下一阶段，而不宣称可入场或完整 native VMAP。
