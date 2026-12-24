# P1-B4 现代 ADT 多层液体拓扑证据（2026-12-24）

实际目标 Map1(30,12) 和 Map1(39,33) 的 source ADT 坐标可读，MAPS v9 导出严格拒绝 multiple liquid layers。不能删除后续层、将不同液体类型压成单一类型、用最大/最小高度猜测真实液面；legacy MAPS 每 cell 仅一 entry，现有液面网格不足以承载重叠层。先做只读、精确层覆盖拓扑，作为下一阶段多层格式和 native 查询设计的必要证据。

- 对 MH2O 所有256 cell 和每 cell最多64个 bounded layer，沿用已经严格验证的层位置、实际 bitmap（零 offset 表示完整矩形）以及 8×8 cell square 范围。针对每层生成64-bit coverage mask，按 cell 求 union、overlap distinct squares；记录多层 cell、实际有多个 wet layer 的 cell、最大层数、不同 wet liquid type 的 cell。独立于 LVF0 解码/导出，与目前液体样本计数区别。
- 只读聚合数字和 type/format 证据，不生成或改变 legacy MAPS；layer count 超上限、bitmap越界仍失败；不能表示的多层仍严格拒绝 grid export。先核对具体两块和现有单层 pilot，若重叠或不同类型存在，需下一阶段独立 layer-preserving sidecar/native 按高度查询的明确格式与验证，不用 flatten workaround。
- 合成测试同类型不重叠、重叠、不同类型、bitmap空区域、超层数拒绝，原 terrain 测试保持；真实 Map1(30,12)/(39,33) 和已验证 Map0(32,48) 对比聚合，记录真实是否重叠、每 type/vertex format 与限制。任何候选起点仍不是授权或可行走证明。

## P1-B4 实测

C++ CASC 2/2（0.04 秒），合成 disjoint/overlap/different type/empty bitmap/65层拒绝通过。真实只读三块：
- Map1(30,12): 10 liquid cells、15 层，最大3、4 多层/多 wet layer cells，93 个**重叠 wet squares**，同 cell 液体类型未冲突；type1319，raw6241/6240/6245，均 material130/effective LVF0，1215 高度与 depth 样本、wet layer squares354。
- Map1(39,33): 113 cells/114层，最大2、1 多 wet layer cell，0 重叠 square，但同一 cell **不同 wet type** 1；type1240/1250，raw20342/42，均 material130/effective LVF0，9234高度与depth样本、wet layer squares5592。
- Map0(32,48) pilot: 43 cells/43层，最大1、无重叠或 cell type 冲突，3483 samples，1180 wet squares。三个真实源读取均 exit3（Map DB2 已知加密尾部），LVF0 层样本完整。已确认两拒绝块均不适合传统单 entry/height grid，必须保留分层与类型。无导出、不压平。
