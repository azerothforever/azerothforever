# P1-B3 / P4-A6 开局候选目标 MAPS 图块小批验证（2026-12-24）

P4-A5 实测 40 个旧候选组合 8 点、7 近地形点涉及5个真实 tiles；Map0(32,48) 已有独立 pilot maps/0004832.map，不重复。优先 Map0(31,43)、Map1(30,12)、Map1(32,37)、Map1(39,33) 四新 tile（5 个近地形 tile 含 pilot）。当前 C 盘约4.36GB free，保留既定1GiB、每 tile 1MiB 与最多4新增预算；无界导出禁止。差16.883 的 Map0(28,28) 可能室内/地下或版本差异，仍保留未知，暂不按地面修改出生。

- 扩展已有 MAPS plan/run CLI 可选明确 map:x:y（重复/无根引用/跨 map 过滤冲突拒绝，仍遵循 manifest、ledger、空间预算及文件完整性）。只请求上列四块；每一块验证 source ADT、独立 MAPS、实际 native runtime 采样，不复制现有文件，不提交导出资产。
- 已存在 pilot 只读使用明确路径；可用新 batch ledger 通过 recover 的身份/hash 校验。针对原候选点坐标再次调用独立 MAPS inspect 与 native probe（非中心点），与当前本地源 ADT 高度/area/hole 校验。若块缺失、格式未支持、样本不一致，明确未通过，保留所有失败证据，不覆盖和不猜测其他块。输出逐点状态与计数。
- 不涉及 VMAP/MMAP 或实际授权/角色出生；后续优先独立碰撞导航、安全真实起点和 target 协议证据，未经验证不得开启创建。测试明确选择与恢复跳过、缺 root 拒绝、native 指定点，实际小批仅生成忽略路径数据，保持安全界限。

## 实测

Python 10/10。按明确选块运行4个独立1MiB预算：Map0(31,43) 133192 bytes、Map1(32,37) 132680 bytes 成功，均源 ADT/独立 MAPS/native 中心点三方一致、hash/ledger 已落本地忽略目录；Map1(30,12)/(39,33) 因存在多个液体层不能由 legacy MAPS 安全表示而拒绝，失败记录保留，未输出/覆盖地图。原有 Map0(32,48) pilot 保留。真实精确候选点复核 8/8 源样本，5/8 native exact coordinate（覆盖19组合），高度/area/hole 三方一致；两个多层 tile 的点及差16.883的未知点尚无可验证 artifact。两新增文件共265872 bytes。不代表 VMAP/MMAP 或正式起点可用。
