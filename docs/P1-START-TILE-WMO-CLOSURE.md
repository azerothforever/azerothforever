# P1-C3 实际 WMO 记录短缺的引用闭合证据

## 目标与边界

P1-C2 实测 Map1(32,37) 7 个干燥可读组及126实际模型、62个选中嵌入，两个 root（113164 声明131/实际130，113169 声明74/实际71）被明确 blocked。所有已读取 group refs 位于实际范围，但需要独立举证：是否每一个实际完整定义都由保留组引用、所有 MODS 范围是否闭合、所选集合是否准确、声明超出的索引是否确实不存在且未被任何可读组引用。禁止重建或填补声明中缺失的记录，也禁止单凭通过此检查就开放现有生产 exporter。

## 设计与证据合同

- 复用有界 --collision-plan 的 strict native CASC FileDataID 读取（累计512MiB，组<=128、定义/选中<=2048、模型<=512），为每个 root 输出实际 MODS set index/start/count；为每 base group 输出引用索引集合（去重，但同时记录原始引用数，保留 skip 标志）；为每 parent 输出实际 selected 索引集合。每项标明源 root、group FileDataID、parent UniqueId，逐条数值、无原始文件输出；全部本地运行并仅提交聚合证据。
- 独立 Python 验证 exact root/group/parent identities、每个 set 和组索引在 [0,actualDefs) 内、无重复已去重索引或遗漏任何 group/parent；从保留组的唯一 refs 与 union(set0,parentSet) 独立计算选中集合，逐索引与 C++ 对账，确保缺失声明索引 [actualDefs,declaredDefs) 无任何 MODS 范围或 base group refs。计算所有实际定义是否被全部 base group / 保留组覆盖、所有 MODS 并集是否覆盖，若有缺失则明确 blocked。
- 对这两个计数不一致的精确根，只在所有实际定义闭合且被保留组覆盖、所有 set 范围和 refs 都合法、parent 选择与独立计算完全一致时标记 reference_closure_verified 候选证据，并保留原 declared/actual 差值与 blocked 状态。没有此证据的其他根不放行，也不自动放宽之前 exporter。下一阶段如需生成验证资产，需先设计 exact root/parent/结构范围、重新验证所有选择和计数及源 CASC integrity，不添加不存在的定义。
- 合成测试包含重复/超界 index、缺 group、漏/多 selected、空 set、overlapping sets、缺实际 coverage，以及声明短缺但真实 refs/sets 闭合的情况；真实 Map1(32,37) 全5 roots/7 groups/5 parents 逐项核验。

## 验收

实际两个短缺根的 set 范围和 retained refs 是否覆盖所有实际记录，选中 27/35 的具体索引与独立 Python 一致。任何声明不存在的记录保持缺失，原子计划仍保持 blocked_parents=2。C++ CASC 与全部 Python 回归通过；本阶段不生成任何模型文件、VMAP/MMAP，不修改客户端或生产服务。之后另行按证据决定受限通用 exporter，并核验完整图块。

## P1-C3 实测

真实 Map1(32,37) 5 roots、7 base groups、5 parents 全部逐索引独立对账。root113164 MOHD131 / actual130，MODS union 130、全部组refs 130、保留组refs 130；parent173791 set2 的独立选中集合与 C++ 27 个逐索引一致（13 collidable、14 empty）。root113169 MOHD74 / actual71，MODS union/全部组/保留组均 71；parent340064 set2 35 个选中逐索引一致（15 collidable、20 empty）。三空 definitions 根 set/group/selected 亦严格闭合。声明缺失索引 [130,131) 和 [71,74) 不在任何实际 set 范围或 base group refs 中。五根 reference_closure_verified=true，但原 collision-plan blocked_parents=2、dry_candidate=false、complete_vmap=false 保持原状。未填补记录、未导出。C++ CASC 2/2（0.04 秒）、CASC Python 39/39、C++ codestyle 全通过。下一步仅针对此经证据闭合的实际结构设计独立有界 local exporter，不放松旧默认解析。
