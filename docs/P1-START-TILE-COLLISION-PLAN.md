# P1-C2 小型真实开局图块通用碰撞提取预检

## 目标与证据

P1-C1 选 Map1(32,37)：330 M2 实例/96模型，5 WMO parent/root（113164/113167/113169/113172/113174），7 base group、205 embedded definitions；已有完整 native MAPS。Map0(31,43) 次序第二。旧 pilot WMO 导出依赖固定 root/parent 和预期数量，不宜复制硬编码。先实现任意有界小图块的实际父对象、组和选中嵌入模型只读预检，明确不可表达的 flags/液体/组，不产生 VMAP 或 MMAP。

## 边界与结构

- 重用 P1-C1 的严格 Obj0/Obj1 解析和局部唯一实例规则。抽取同一 helper 返回 ObjectTileInventory，校对 WDT 与 Obj FDID。添加 --collision-plan，仅接受明确图块/世界点。拒绝源实例 >2048、WMO roots/parents >32、base groups >64/root 或 >128/tile、合计 embedded defs >2048、selected instances >2048、M2 模型（直接与嵌入并集）>512。文件读取前严格检查单文件 128MiB 上限以及累计 512MiB 源字节预算；不无限打开/分配、不写磁盘、不提交资料。
- 每唯一 WMO root 读一次 root/embedded，再验证每 base group 的 geometry、MPY2、wide index、BSP/unique triangles、skip flag/name（沿用已核验 ShouldSkipWmoGroup），分开报告保留与排除组。所有 group/model references 必须可读且唯一、范围正确。MLIQ/原始 liquid ID 有意义时明确计数和解析候选 type/material（必要时只报未验证）；不假定 dry 或忽略视觉/真实液体。未知情况拒绝后续导出，不做假兼容。
- 对每一个真实 parent UniqueId、DoodadSet，从该 root 保留组的 references 通过 SelectWmoDoodads 严格取实际集合，输出 selected/collidable/empty/model count/源 flags 掩码/parent flags/scale。缓存直接和嵌入 M2 的文件 ID，ReadM2Collision 真正验证三角形并按实例分别计数；直接无碰撞和选中无碰撞都明确记录，不默默省略失败。仅标记现有已验证的通用子定义 flags 0x0..0x3、parent flags 0x8 或0xC/unit scale；如不符合标记待决，不复制旧 pilot root 特殊放行。
- 输出独立 Python 对账：源 placement/父数量、根/组/skip/液体、每父 selected=collision+empty、直接 collision+empty=unique M2、唯一 M2 并集数、严格字节预算以及所有父/root 身份。Map1(32,37) 实测后才能决定下一步通用干燥 WMO exporter 或液体/flags 专项；失败保留原因，不假称全 VMAP。

## 验收

C++ CASC 单元/合成限额验证，Python 严格输出对账；实际只读 Map1(32,37) 7 个 groups、5 个父、330 M2 的完整预检。可选复用前一清单 exact counts。保留所有真实限制与未知语义，禁止生成/合并新 VMAP/MMAP，禁止修改客户端，下一阶段另行文档+有界导出验证。

## 实测异常及保守处理补充

Map1(32,37) 的 root 113164 实际 MOHD 声明 131 个定义，MODD 5200 bytes = 130 个完整记录，MODI 428 bytes = 107 个 FileDataID 索引。以前 pilot 的计数特例要求 MODI 数量等于声明定义数，不适用于这个新根；禁止补造缺失定义。仅碰撞预检可显式允许恰好少一条的声明差异并读取实际完整记录，仍严格检查 MODS 范围、全部 group references、MODI 索引和 quaternion，任何超界拒绝。声明和实际记录数不等时根明确 blocked，不开放导出。旧默认 parser/导出条件保持不变。另发现 filecmp.cmp(shallow=False) 同文件时间戳/尺寸缓存会掩盖短时间修改的 raw model，改成分块逐字节比较；保持安全冲突测试不依赖时间差。

另一个真实根 113169：MOHD 声明 74、MODD 2840 bytes = 71 完整记录、MODI 256 bytes = 64 索引。两根的差值并不相同，预检改为只允许声明数大于实际完整记录（仍受 2048 声明上限），绝不插补；严格验证所有 MODS 与组引用，对所有声明短缺根均分类 blocked。默认导出 parser 仍不使用此只读模式。

## P1-C2 实测结果

Map1(32,37) 真实碰撞只读预检完整对账，累计 source 1,332,764 bytes（约1.27 MiB），未导出文件。330 个直接 M2 实例/96 模型，282 个有碰撞、48 个无碰撞；5 个父/root、7 个保留组，0 skip、0 液体、0 组布局阻塞；选中 62 个实际嵌入实例，28 有碰撞、34 无碰撞，直接+嵌入 126 个唯一模型全部读取。父 flags=0xC、scale=1024，所有实际选中 child flags=0。

| root | parent | 声明/实际定义 | 实际引用（去重） | 选中/有碰撞/无碰撞 | 状态 |
|---:|---:|---:|---:|---:|---|
| 113164 | 173791 | 131/130 | 130 | 27/13/14 | blocked（声明短缺1） |
| 113174 | 173792 | 0/0 | 0 | 0/0/0 | 干燥候选 |
| 113167 | 173794 | 0/0 | 0 | 0/0/0 | 干燥候选 |
| 113172 | 173955 | 0/0 | 0 | 0/0/0 | 干燥候选 |
| 113169 | 340064 | 74/71 | 71 | 35/15/20 | blocked（声明短缺3） |

全部保留组的引用落在实际完整定义内；两处计数差异并未补造，当前仍是 dry_candidate=0 / blocked_parents=2。必须先证明这些父的实际记录、MODS 范围及引用闭合并给出明确适配约束，才允许将来单独生成验证资产，而非以声明数填零或无声省略。CASC C++ 2/2（0.04 秒），Python 36/36，C++ codestyle 过；同尺寸时间戳缓存问题通过真实字节比较修复。
