# P1-C4 闭合证据限定的第二个实际图块 raw 碰撞验证资产

## 目标与边界

P1-C2/P1-C3 已实测 Map1(32,37) 有 7 个 dry base group、282/330 直接 M2 有碰撞、28/62 选中嵌入 M2 有碰撞，五根实际引用闭合，两根声明短缺1/3条不意味着缺失记录可重建。仅为这一精确 tile 生成可独立核对的本地 raw collision 候选，不开放生产进世界、其他图块或任意 WMO 的放宽导出。游戏衍生数据只保存在新建 ignored 验证子目录，不提交、上传或覆盖。

## 源身份和精确局部允许条件

- Build71619 map1 (32,37)，WDT 782779 / root ADT784900 / obj0 784901 / obj1 784902，strict CASC file reads；局部完整对象 inventory 无冲突、直接 M2 330/96 models，5 WMO exact parents。现有 --collision-plan 的 blocked 统计不改，新增仅验证用 --dry-collision-tile-output，并在 native G3D build 生效。
- 显式完整集合：

| root | parent | base group FileDataIDs | declared/actual defs | MODS ranges (start,count) | set / selected / collide |
| --- | --- | --- | --- | --- | --- |
| 113164 | 173791 | 113165,113166 | 131/130 | (0,0),(0,103),(103,27) | 2 / 27 / 13 |
| 113174 | 173792 | 113175 | 0/0 | (0,0) | 0 / 0 / 0 |
| 113167 | 173794 | 113168 | 0/0 | (0,0) | 0 / 0 / 0 |
| 113172 | 173955 | 113173 | 0/0 | (0,0) | 0 / 0 / 0 |
| 113169 | 340064 | 113170,113171 | 74/71 | (0,0),(0,24),(24,35),(59,12) | 2 / 35 / 15 |

- 每次重新读取全部实际 MODD（不填 4 条不存在的记录），仅两个声明短缺根使用前置已验证 preflight 模式，检查精确声明/实际数、MODS 范围等于上表、所有真实 definitions 由实际组refs 与 sets union 完整覆盖、选中 indices 逐值等于上表 set0/parentSet 的闭合集合。所有组完整、dry 或原验证 legacy dry15、无 skip/split/wide/真实液体、BSP有效，父 flag=0xC scale1024，选中 child flags=0。任何差异立即失败，无部分成功；其他三个根使用默认 parser。

## 实施

1. 复用 CollisionPlanBudget（source<=512MiB、perfile128MiB、模型<=512），ReadTileObjectInventory 严格局部唯一身份。缓存实际 read+ReadM2Collision，针对碰撞三角形非空模型调用既有 SerializeRawM2；每 root 组数据齐全后用既有 SerializeRawWmo(root,groups,true,false)，不做模型简化。嵌入 child 使用原 native G3D ComputeEmbeddedM2Transform。
2. 保留所有直接和 WMO 原 UniqueId；在同 tile 原始ID全部保留的集合上，给被选中且有碰撞的嵌入 (parent UniqueId,index) 按排序确定性分配从 0x80000000 开始的无冲突本地ID；禁止跨图块复用。记录局部索引注册表（仅 ignored）。raw WMO 与 M2 FileDataID 重叠拒绝，重复引用同模型保留同一文件、并逐字节验证。生成统一 dir_bin，预计 282 direct + 5 WMO + 28 embedded 共315 collision instances，必须实际核对，不能伪造 collision-free 记录。输出 raw files、dir_bin 与 registry 前全部读取/核验完成且累计输出<=64MiB；仅允许 canonical 的直接 verification 子目录、必须已存在且为空，不允许 symlink 外部目标或覆盖。
3. 独立 Python 读回 raw file format、组/模型引用、315 exact unique entries、所有 native source coverage 计数；核对 registry 28条、原 parent/root 身份及局部新ID，严格模型集合（只读本地 raw），不提交资产或 registry。合成 helper 重复/冲突/容量测试；CASC C++和Python全套、lint。此阶段不进行 native assembler/MMAP；下一阶段另文档将已验证 raw exact tile 用原生 assembler/native MMAP generator 覆盖并检查精确开局点。

## 风险及验收

声明缺失的四条记录仍不存在，允许条件仅此已闭合的实际根/父/组/索引；默认 parser/exporter 及 pilot 不变。任何源变化、超预算、不支持的 flags、液体或实际 collision-free 计数差异拒绝。实际本地 raw 315 实例与所有模型绑定完整后才算此阶段成功，仍不代表真实客户端登录或世界进入。
