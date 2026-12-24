# P1-C1 开局附加图块对象清单与碰撞提取预检

## 目标

P5-B3 只有 Map0(32,48) 已完整核验 VMAP/MMAP；P1-B3 另外两张开局图块 Map0(31,43)、Map1(32,37) 有真实 native MAPS，仍缺完整对象碰撞和寻路。先确定它们的真实 Obj0/Obj1 对象、实例与模型规模、WMO root 和嵌入装饰复杂度；逐步扩展而非复用 pilot 的硬编码 root/UniqueId 或忽略 WMO。

## 设计

- 新增只读 bounded object inventory 适配：对明确 map/tile 从已验证 WDT 文件定位 Obj0/Obj1；只读取已有对象 ADT，不导出任何游戏模型。不支持旧名字、缺 Obj 文件、未验证 FDID、无效 ID/变换、冲突 UniqueId 即拒绝。M2 复用现有 DeduplicateM2Placements；WMO 以完整源字段比较同 UniqueId，重复一致可以合并，冲突和跨 M2/WMO 相同 ID 均拒绝（局部清单，不是跨 tile registry）。每 tile 限定最多 16384 原始 placement，最多 4096 models/root，限制单源文件现有读取上限；超限报告并停。
- 汇总 M2 source/unique/duplicate/unique FileDataIDs、WMO source/unique/duplicate/root 数目；每 WMO root 列出 FDID、实例数量，root header group refs/LOD/embedded definitions/doodad sets。只读取根头及已验证结构，不遍历所有 groups 或 embedded M2 直到下一阶段明确范围。WMO 根缺失标记 incomplete；禁止输出完整 VMAP 成功。
- Pilot Map0(32,48) 对照先前已真实验证 8 WMO/454 collidable M2 等完整资产；新增 Map0(31,43) 和 Map1(32,37) 实测清单，按 WMO 根数量/复杂度和 M2 数量选择优先新图块。独立 Python 验证清单总数、唯一 root 和计数恒等式，合成 duplicate/conflict/invalid/cap 测试；不落原文件/完整模型清单入库。
- 若有确证零 WMO 且 M2 处理完整，单独文档定义 bounded M2-only native assembler + MMAP + exact point；若有 WMO 先设计通用 root/group/embedded pipeline，原 P1-V8 合并 pilot 仍不改为伪通用。下一阶段必须明确空间和大小预算、只生成新 ignored verification 子目录、不覆盖之前数据、不删除原始客户端。

## 验收

C++ CASC 回归及 Python 独立检查通过，三张实际 tile source 身份和数量一致、无 WMO missing 被掩盖，报告优先选择及 blockers；不宣称任何新图块已具有 VMAP/MMAP，生产世界不变。

## P1-C1 实测

CASC C++ 回归 2/2（0.28 秒），Python 33/33，C++ codestyle 全通过。三张实际对象图块只读重新核对，全部 Obj0/Obj1 对应 WDT manifest、无 legacy 名称、无跨类型 ID 冲突、重复数为零；15 个 WMO root 的 base group 引用全部完整，仍未遍历子组或导出。

| map(tileX,tileY) | M2 placements / models | WMO parents / roots | base groups | root embedded defs | 未支持父 placement flags |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0(32,48) | 785 / 76 | 8 / 8 | 327 | 7133 | 0 |
| 0(31,43) | 742 / 122 | 2 / 2 | 19 | 506 | 0 |
| 1(32,37) | 330 / 96 | 5 / 5 | 7 | 205 | 0 |

两张缺完整 VMAP/MMAP 的图块均有 WMO，不能当 M2-only 输出。按实际 group、embedded defs、M2 模型数而非只看 root 数量，优先 Map1(32,37)：5 roots 113164/113167/113169/113172/113174，共 7 group、205 root embedded defs；现有完整局部 MAPS。Map0(31,43) 之后处理 110345/113862（19 groups）。此阶段没有生成任何原始资产/模型，后续先做精确 WMO parent/组与实际嵌入选择预检，再有界输出。
