# P1-D1 多层液体图块真实开局点精确覆盖查询

## 目标和边界

P1-C8 已完成三个原生几何图块，8 条开局候选记录中 5 条具备完整的局部 MAPS/VMAP/MMAP 证据。剩余记录所在 Map1(30,12)、Map1(39,33) 的 MH2O 多层数据不能无损转换为旧 MAPS，原代码正确拒绝。P1-B5/B6 已产生并独立校验本地 MLQ2 sidecar，此阶段把真实旧开局坐标与 ADT 源证据、精确液体覆盖查询联系起来，不选择单一液层、不表示角色可以入场、不删除液体或覆盖原地图。

## 实施

1. 通过 verify_start_candidates.py 读取 8 条源候选及 bounded batch manifest，筛选其余 3 条候选。固定只读 Map1(30,12)、Map1(39,33)，并以 Map0(32,48) 已验证 pilot 作为回归。确认 build/map/tile/WDT/root 与现有 MLQ2 header 一致，源 report identity 一致；sidecar 必须是 verification 直接目录真实文件、大小 <=8MiB，前后 SHA256 不变。
2. 保持 C++ TerrainSamplePoint 的 float32 坐标与运算边界：row = f32((32-worldX/533.33333-tileY)*128)，column = f32((32-worldY/533.33333-tileX)*128)，确认 tile floor 和 [0,128)；cell 为 floor(row/8)*16+floor(column/8)，局部 col,row ∈ [0,8)。拒绝 NaN、错误 tile、越界、无穷。以不对称合成坐标严格验证行列不会交换；保留原有 .25/.75 固定查询。
3. 复用 verify_liquid_query.py 的独立 MLQ2 解析和 coverage bitmask，提取每层四角高度、depth、type、raw、sound、fishable/deep/attributes。按真实小数坐标四权重双线性独立插值，与现有 forever_liquid_query native CLI 对比层数、字段、每层候选高度。空覆盖返回空，实际无液体不推定整图 dry；hole 与 height mismatch 保持独立证据和原结论。
4. 记录每条候选的真实 source terrain/area/delta/hole、tile/cell/local coordinates、覆盖层数/types及候选高度；只能说明读取的局部点液体证据。缺少 native MAPS 的位置仍标记 geometry unavailable，真实 source 高度偏差不修改角色。CLI 不写游戏数据，真实数据和派生文件不提交。
5. 验证三 tile 的原真实 sidecar 查询与新增真实开局查询，synthetic fractional/axis/cell boundary/NaN/identity/dry tests；CASC C++ / Python，原地图路径保持。仅提交工具、测试、中文开发文档。

## 验收

所有三条剩余候选均有可追溯的实际源 ADT 与 MLQ2 点证据；原 native geometry 未改变，不能将局部空覆盖视为旧地图转换成功或真实入场授权。下一步多层图块实际碰撞 inventory/plan，设计保留多层语义的 runtime 路径。
