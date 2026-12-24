# P1-D1 多层液体图块真实开局点精确覆盖查询

## 目标和边界

P1-C8 已完成三个原生几何图块，8 条开局候选记录中 5 条具备完整的局部 MAPS/VMAP/MMAP 证据。剩余 3 条记录中两条分别位于 Map1(30,12)、Map1(39,33)，其 MH2O 多层数据不能无损转换为旧 MAPS，原代码正确拒绝；另一条位于 Map0(28,28)，源高度与旧位置差 16.883，既无已验证 MAPS 也无已验证 MLQ2，单列源证据。P1-B5/B6 已产生并独立校验本地 MLQ2 sidecar，此阶段把真实旧开局坐标与 ADT 源证据、精确液体覆盖查询联系起来，不选择单一液层、不表示角色可以入场、不删除液体或覆盖原地图。

## 实施

1. 通过 verify_start_candidates.py 读取 8 条源候选及 bounded batch manifest，筛选其余 3 条候选。固定只读两个多层图块 Map1(30,12)、Map1(39,33)，并以 Map0(32,48) 已验证 pilot 作为回归；Map0(28,28) 只报告 source terrain，不虚构液层。确认 build/map/tile/WDT/root 与现有 MLQ2 header 一致，源 report identity 一致；sidecar 必须是 verification 直接目录真实文件、大小 <=8MiB，前后 SHA256 不变。
2. 保持 C++ TerrainSamplePoint 的 float32 坐标与运算边界：row = f32((32-worldX/533.33333-tileY)*128)，column = f32((32-worldY/533.33333-tileX)*128)，确认 tile floor 和 [0,128)；cell 为 floor(row/8)*16+floor(column/8)，局部 col,row ∈ [0,8)。拒绝 NaN、错误 tile、越界、无穷。以不对称合成坐标严格验证行列不会交换；保留原有 .25/.75 固定查询。
3. 复用 verify_liquid_query.py 的独立 MLQ2 解析和 coverage bitmask，提取每层四角高度、depth、type、raw、sound、fishable/deep/attributes。按真实小数坐标四权重双线性独立插值，与现有 forever_liquid_query native CLI 对比层数、字段、每层候选高度。空覆盖返回空，实际无液体不推定整图 dry；hole 与 height mismatch 保持独立证据和原结论。
4. 记录每条候选的真实 source terrain/area/delta/hole、tile/cell/local coordinates、覆盖层数/types及候选高度；只能说明读取的局部点液体证据。缺少 native MAPS 的位置仍标记 geometry unavailable，真实 source 高度偏差不修改角色。CLI 不写游戏数据，真实数据和派生文件不提交。
5. 验证三 tile 的原真实 sidecar 查询与新增真实开局查询，synthetic fractional/axis/cell boundary/NaN/identity/dry tests；CASC C++ / Python，原地图路径保持。仅提交工具、测试、中文开发文档。

## 验收

两条多层候选均具可追溯的实际源 ADT 与 MLQ2 点证据，第三条独立报告高度差异与无 sidecar；原 native geometry 未改变，不能将局部空覆盖视为旧地图转换成功或真实入场授权。下一步多层图块实际碰撞 inventory/plan，设计保留多层语义的 runtime 路径。

## P1-D1 真实点验证

| 图块 | legacy XYZ | source height/area | cell / local column,row | MLQ2 coverage |
|---|---|---|---|---|
| 1(30,12) race4 | 10311.299805,832.463013,1326.410034 | 1326.41 / 188 | 167 / 0.2088775635,5.288032532 | 空 |
| 1(39,33) race2/8 | -618.518005,-4251.669922,38.717999 | 38.7179 / 363 | 47 / 4.400787354,4.444322587 | 空 |
| 0(32,48) race1 pilot | -8949.950195,-132.492996,83.531197 | 83.5309 / 9 | 195 / 7.798318863,3.9880600 | 空 |

两条多层图块的精确出生点查询为空仅代表当前方格没有液层覆盖，整图多层并未消失，不允许以此绕开旧 MAPS 严格拒绝。三条均 source hole=false。另一条 race5/五种 class 的真实记录位于 0(28,28)，WDT775971/root777127，legacy XYZ (1676.709961,1678.310059,121.669998)，真实 height138.553/area154、hole=false、delta16.883、near_terrain=false，无已验证 native MAPS 或 MLQ2；不搬动角色。

侧车文件 20027/7007/53042 bytes 与 SHA256 前后一致。真实 MLQ2 原 9 点回归（含双层 overlap、mixed type、dry）全部保持，新增三个精确点用独立 Python 坐标和 native query 比对。错误 root、NaN、边界、cell256 被拒绝。CASC C++ 2/2、Python 46/46。仍为 5/8 完整局部几何证据，3/8 geometry unavailable，并非入场授权。
