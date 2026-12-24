# P1-D2 剩余图块有界物体和碰撞预检

## 目标

P1-C8 三个原生碰撞图块具备 5/8 局部候选证据。P1-D1 真实报告表明另外两条候选位于多层 Map1(30,12) 与 Map1(39,33)，精确点液体覆盖空，但整图仍不能无损写入旧 MAPS；第三条 race5 位于 Map0(28,28)，真实旧 z121.67/源138.553，差16.883，另列 source-only，不自动搬迁。此步先对两个多层图块进行有界物体/碰撞/闭合预检，为保留现代液层的原生运行时规划数据范围。视源数据可读情况同步记录 mismatch 图块的只读物体清点，绝不宣称可入场。

| map/tile | WDT/root ADT | obj0/obj1 |
|---|---|---|
| 1(30,12) | 782779/784305 | 784306/784307 |
| 1(39,33) | 782779/786440 | 786441/786442 |
| 0(28,28) | 775971/777127 | 以完整 source manifest 的精确引用核对 |

## 实施

- 复用验证 manifest、ReadTileObjectInventory、PlanTileCollision 与 Python independent parser；原三个固定图块默认不变，增加两多层图块明确选择。不使用外部资产或不受限的全图提取。对 Map0(28,28) 源差值单独标识，可只读探测但不当有效入场候选。
- 第一层 object inventory 严格核对 source WDT/root/obj0/obj1、direct source/unique/duplicate/models、WMO parent/root/group refs、declared defs、flags。保留不完整的 root 错误；若 inventory 不完整则不制造 collision plan 成功。
- 第二层复用现有 source collision budget（512MiB总、单文件128MiB，限制 groups/model/defs/selected 等），查询 M2 collision/empty、WMO retained/skipped/wet/flags/LOD/BSP、MODS range/MODD actual/MODR refs/parent selection。现有函数若拒绝，记录严格原因；禁止放宽限制、部分输出、替代模型或重建缺失 defs。
- 仅在 complete plan 时独立验证计数和集合关系；closure true 只表明实际引用完全闭合，不解除 liquid/shortfall/unsupported 条件。新 verifier 输出 map/tile、inventory、plan/closure 或 status/reason。任何预算、实际源身份、数据完整性问题都如实报告。
- 全部为只读验证，不生成 raw/VMAP/MMAP、旧 MAPS、不改变 MLQ2 或客户端/数据库。测试原固定三图块、合成身份/不完整 plan 处理、CASC C++/Python。根据实测结果决定下一步第三/多层新格式、碰撞支持而不是猜测。

## 验收

两个 multilayer tile 的真实 source inventory 与 collision plan/明确 blocker 可追溯；mismatch tile 单列，不授权入场，不改变 legacy strict refusal。文档和程序提交 main，原资产不变。

## P1-D2 真实预检结果

| Tile | direct M2 / models / collision | WMO parents / roots / groups | declared defs / selected / collision | source bytes / model union |
|---|---|---|---|---|
| 1(30,12) | 542 / 56 / 434 | 2 / 2 / 24 | 635 / 635 / 181 | 2856224 / 122 |
| 1(39,33) | 574 / 159 / 425 | 11 / 9 / 24 | 214 / 129 / 108 | 4325962 / 201 |
| 0(28,28) | 642 / 70 / 未查 | 5 / 5 / 27 | 598 / 未查 / 未查 | 只读 inventory |

- Map1(30,12)：root111098/parent138950，451 declared = actual、set0 select451/collision32；451 MODS/全 group/retained refs 均覆盖，但 111107/111108/111109/111112 真有液体（liquid type15，has_liquid=1），4 个 group 阻塞、closure false，不能作为 legacy dry；root112832/parent163142 184/184、set1 select184/collision149、11 dry groups/closure true。24 retained/0 skipped；原 plan 一父项阻塞。
- Map1(39,33)：24 dry groups，无 blocked group；9 root 实际闭合全部 true。root110985/parent175999 declared38/actual26，全 MODS/all/retained coverage26、set0/selected26/collision22，缺12定义不得补造，原 plan 一父项仍阻塞。root107915 三个独立 parent 451824/451825/451835 共享同一 root，均无 MODD，必须复用模型并保留各 placement，不能当重复删除。其他 parents 254174/255168/274287/350509/451823/71542185/71542195；actual 计划为 425 direct + 11 WMO + 108 embedded = 544 候选碰撞实例，尚未导出。全部 parent flags12/scale1024/child flags0。
- Map0(28,28) WDT775971/root777127/obj777128,777129，五 root106695/106800/106803/110650/111551 全部 inventory 可读且群组引用完整；仅 inventory，原 source height mismatch 16.883 保留。
- `python -B tools/forever-casc/verify_remaining_collision.py` 独立验证上述 actual 完整 plan 和 root closure；CASC2/2 Python49/49（包括失败状态不得误报 complete、未计划 identity 拒绝）。此步无 raw/native 导出，未改变 MLQ2 或 MAPS。下一阶段重点为真实多层图块精确地形/液体数据组合格式，之后处理各自碰撞限制。
