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
