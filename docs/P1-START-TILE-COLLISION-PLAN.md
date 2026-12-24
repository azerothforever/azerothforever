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
