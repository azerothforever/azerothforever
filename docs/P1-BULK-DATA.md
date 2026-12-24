# P1-BULK — 现代 71619 地图数据批量计划与断点验收

## 当前已知边界

目标本地 `C:/wow/World of Warcraft`，wowf cn 1.60.1.71619；预检通过。本项目已在 75/81 可读 Map.db2 行基础上验证 Map0(32,48) 的 ADT 高度、液体、MAPS v9、VMAP/MMAP 与 native path 等专项。其余地图/图块必须实际检查；6 条 encrypted 尾段不可读，绝不猜测、从旧客户端/参考替代、恢复未授权内容。正式客户端的世界认证尚未验证，不把地图样本当作完整地图或可玩服务器。

## B1：只读 inventory（先实现）

- 复用固定 CascLib 本地打开与严格 WDC5 reader；FileDataID 1349477、layout D43AFAC3，记录实际 declared/readable/unavailable/copies。新增显式 `--map-inventory` 选项，仅允许 Map.db2；遍历 validated RecordIds 和已解析 copy id，按 ID 稳定排序，使用现有 ReadMapReference 验证 directory/WdtFileDataID。记录可用引用、无 WDT、无法读取字段，区分加密段未读，禁止把缺失标成有效；只打印数字/必要 metadata，不输出原始资产，不写客户端、不下载网络数据。
- 后续 B1b 按有效 WDT FileDataID 去重读本地 WDT，严格解析完整 MVER/MPHD/MAIN/MAID（若存在）和 64×64 tile index；计数 present、Root/Obj0/Obj1/Tex0 可读 ID 与 WMO-only map 等类型。WDT 没有 tile 或缺 root 与损坏/未知格式区分；绝不将未验证 tile 传给旧 core。使用固定上界和分批，只读清单记录在忽略目录，不先批量提取。
- Synthetic fixture 验证排序、复制、缺字段/未知 layout、加密不可读计数和没有 WDT 的行；真实本地 output 核实所有可读 Map.db2 行。逐步记录具体 map id WDT 元数据、失败原因和真实覆盖率。

## B2：批量可恢复导出/验证

- 在只读 inventory 确认后以 Map ID、tileXY、RootADt/ObjADt FileDataIDs、目标 build、输出格式为唯一 key；只使用已验证的转换器与本地原内容。独立 ignored 目录 per-build，manifest managed by deterministic tool，按 tile 原子写临时文件后校验/rename（绝不覆盖现有正式 data 路径），每 tile 状态：pending / succeeded / unreadable / incompatible / failed；恢复时验证文件大小/完整性，不盲目重提已校验图块。
- MAPS、VMAPS、MMAPS 自己验证最小字段与 native consumer；不将普通 MAPS 高度成功伪装成碰撞/寻路成功。全图 map0 等按小批运行、限制并发和 I/O，先估算磁盘/时间，若缺资源暂停相应批次而继续独立工作。测试使用 isolated/generated build 目录，包含加密/缺失读取不产生虚假文件，失败详细可重试。
- 在较完整 native worldserver 启动前，还需现代 DB2 runtime fields、版本对应地形/碰撞/寻路/角色、现代 network/wp auth 一致验证。任何输出资产留在用户本地，不提交游戏资产、密钥或加密材料。


## B1/B1b 实测（2026-12-24）

`--map-inventory` 实现基于 validated Map record/copy 的顺序目录，独立 WDT inventory 解码保留 present tile、root/obj/tex ID 元数据、缺失 MAID/根 ID 与全局 WMO chunk 标识，现有 ReadWdtTile 复用 inventory 严格选择。合成 WDC5/WDT 回归 **2/2**（0.04 秒），目标本地 71619 实测：

- Map.db2 81 declared、75 readable、6 encrypted unavailable；75 个已读行全部 Map 字段解析成功，无字段失败。2 个无 WDT reference（3217、3218）；73 个唯一 WDT 尝试，69 个可读，4 个不可读/不支持（13、2981、3052、3109），21 个可读 WDT 无 terrain tile（仅据 metadata 分类，部分存在全局 WMO chunk）。
- 真实 3322 个 present tile 引用，3322 个均有 root ADT FileDataID；Map0 736，Map1 988。仅证明 WDT reference 存在，不保证每个 ADT、M2、WMO/MH2O 可读或已有服务端 artifact。整体仍 partial exit=3；没有原始资产导出。
- 已知 Map0 (32,48) 真实 WDT 及 ADT 回归成功：256 MCNK/37120 高度样本，采样高度 83.5309、area9、43 liquid layer，保持原验证结果。

### 批量空间与下一步

当前 C 盘实际可用约 5.62 GB（十进制）；既有单 tile MAPS 样本 200540 字节、mixed VMAP 样本目录约 43.8 MB、MMAP 验证目录约 45.1 MB（含日志/配置）。这些不是稳定每 tile 成本，模型共享与稀疏差异很大，不能直接估算全图完成空间；但现有空间不足以无上限运行全量批任务。B2 先实现有界 manifest 与小批实测、避免重复几何、使用显式输出容量预算；只写 ignored 验证目录，不删除用户文件或使用现有正式地图。待获得充足空间与独立覆盖验证后再扩展。


## B1c 可恢复数值清单

`--map-inventory --inventory-output <new .tsv>` 保存数值 Map/WDT/ADT ID、坐标/缺失状态、固定 build/layout header 和完成计数 footer，严格限制新文件位于 ignored verification 目录，禁止覆盖。真实 `build-forever-casc/verification/map-inventory-71619-v1.tsv` 220909 bytes、75 map rows / 3322 tile rows / 3322 root refs / 6 encrypted unavailable，独立 Python 验证器检查 target、列、唯一 tile、对应 WDT、root 状态和 footer，2/2 unittest（含截断、重复、错 root、错 WDT、错版本/计数拒绝）及实际 manifest 校验通过。SHA256 `2262cf5e168115da38e8f0e6d73a5e625f820d8796ef963a09e9706e6f2a2943`。清单是本地元数据，未上传，也不是 ADT 已解包/已生成 MAPS 的证明。下一步 B2 仅对已校验 root 引用做容量受限小批转换。


## B2a 确定性小批计划（尚不导出）

`plan_map_batch.py` 独立校验整个 TSV，再按 map/y/x 排序挑选有 root 引用的图块；已完成的经过验证 ledger key 可过滤（CLI 当前不把未验证已有输出当作完成）。默认8、最多32 tiles，1–64 MiB 显式预算，预留至少1 GiB，按每 tile 1 MiB 临时 MAPS-only 上限计划；后续实际转换必须测量并强制预算。Python 2/2 测试验证选择、去重过滤、错误预算和空间不足。实际 local 71619 manifest 在可用约5.60GB时按4 tiles/4MiB计划 Map0 (35–38,20)，root IDs 778497、778692、778882、779067；尚未提取，未来逐 tile verify/atomic artifact/ledger 后才称已完成。

## B2b 单 tile 转换、恢复与 native 校验（实施前设计）

- 仅支持 71619 MAPS，目标取 manifest 中唯一 map/x/y + WDT/root reference；运行前重新验证 inventory SHA256，实际探针输出的 map/tile/root/WDT 与选中条目不符则拒绝。选择 tile 内部固定采样点，独立 Python 结构解析（包含高度、区域、洞）、原始 ADT 插值及原生 GridTerrainData 三方比对；洞返回 INVALID_HEIGHT，不能伪装为有地形。原生工具增加独立 --map-only，不宣称同时验证 VMAP/MMAP。
- 无液体 tile 只在 256 个 MCNK 完整、无 legacy liquid 且无未解析 MH2O layer 时序列化无液体 section。未知液体、多个 layer、无法无损表示的洞/共享高度仍失败，不以空值补齐。
- 批次输出限制在项目 build-forever-casc/verification 直接子目录，单次最多 32 tile/64 MiB、每 tile 暂存上限 1 MiB、实际每步检查剩余磁盘 1 GiB 安全线。固定临时文件名便于识别中断，最终文件不覆盖；每条成功记录包含 manifest SHA256、build、map/x/y、WDT/root、采样、长度、SHA256，成功前原子发布，恢复时重新校验文件及证据；失败显式记录，不把未验证文件纳入完成集合。若中断留下未登记文件需人工确认或选择新目录，不覆盖或猜测完成。单进程独占输出目录，禁止并行修改 ledger。记录仅本地 ignored，绝不提交导出文件。

### B2b 实测（2026-12-24）

CASC CTest 2/2（0.04 秒），Python inventory/plan/runner 6/6；包含缺失源证据、错误 root、非有限高度、已有文件拒绝覆盖、无登记文件拒绝、恢复哈希破坏拒绝。Windows native runtime probe Release 编译成功。
- 已有 Map0(35,20) pilot 保留原文件，独立结构及 native 查询高度 -515.563782 / area2399；未重复导出。
- 真实 Map1(0,0)/(1,0) 首次小批 2/2；再次执行自动检查并跳过前两项，新增 (2,0)/(0,1) 2/2，均 200028 bytes、source ADT 高度 -515.187/area876；原始 ADT、独立结构及 native 查询通过，四条带 hash 的本地 ledger 成功。总新文件 800112 bytes。
- 真实无液体 Map0(35,33)，root778562：256 MCNK/37120 source 高度，0 liquid layer，输出 132680 bytes、无 MLIQ、独立结构 55.809/area334，native 55.8089561/area334。未知或不可表示的液体和地形依然拒绝。
- 所有生成文件及 ledger 仅位于 ignored verification。此阶段只是地形网格，绝非全地图、碰撞或导航完成。
