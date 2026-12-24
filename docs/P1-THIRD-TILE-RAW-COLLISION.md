# P1-C7 第三个图块闭合证据限定 raw 碰撞导出

## 范围与前置证据

P1-C6 实测 Map0(31,43)（WDT775971，root ADT777802，obj0/1 777803/777804）全部 19 dry groups，两个 WMO root 的实际 MODD 索引与 MODS / 保留 MODR 全覆盖。原只读计划保持 1 blocked parent，434 declared/392 actual 的 42 个缺失记录不得补造。仅容许此精确身份的本地验证导出，保留 P1-C4 的独立第二图块限制，不扩大常规解析或正式世界加载权限。

| root / parent | group FileDataIDs | declared / actual | MODS (start,count) | set/selected/collision | BSP |
|---|---|---|---|---|---:|
| 110345 / 48527 | 110346–110358 | 72 / 72 | (0,72) | 0/72/30 | 18031 |
| 113862 / 158740 | 113863–113868 | 434 / 392 | (0,392) | 0/392/268 | 13358 |

父 flags12 / scale1024，全部 child flags0。742 direct M2、122 模型；685 collision +57 empty，464 selected embedded/298 collision/166 empty，全部读取模型 183（含空模型）。预期 685 +2 +298 =985 真实碰撞实例。

## 实施与风险

- 复用已有 native G3D ExportDryCollisionTile 函数，以 map/tile/WDT/ADT 精确身份选两组固定 parent evidence。第三图块必须同时匹配父/根/组 FileDataID、声明/实际计数、唯一集合范围、refs union 等于实际完整索引、selected range、flags/scale 与碰撞数。只在 113862 的精确 tuple 允许 preflight 缺口解析；不调整全局读法，不容许其他缺口。第二图块原行为保持。
- 输出 registry 真实 tile 坐标，沿用原始直接/WMO ID、确定性本地合成嵌入 ID、M2 空碰撞不写入、原 native G3D 变换、raw WMO 与 M2 序列化。每个 root 实际 BSP 三角形数量独立核对，不能将候选统计当作原生几何。先 stage 全部资产和计数再写。源 budget 512MiB / 单文件 128MiB、输出 64MiB、1GiB 磁盘保留；仅允许新建空的直接 ignored 验证目录，不覆盖原输出。
- 增加 Python verifier 第三图块固定模式，依据 source plan、closure、reserved/parent counts、模型使用、选中索引、raw dir_bin/registry / WMO mesh 读取严格独立核对。保留第二图块默认和原测试，拒绝混用 registry tile 与 source identity。
- 运行普通及 G3D Release CASC probe；实际生成新目录 start-collision-0-31-43-raw，原第二图块 hashes 不变，错误 tile / 已存在输出 / 非 G3D 拒绝。CASC C++ / Python / style 验证。只提交工具和文档，不提交游戏资产。后续另行设计原生 VMAP/MMAP 及候选点验证。

## 验收

985 实际来源实例，19 dry groups 及两 root BSP 计数精确；所有缺失声明不重建。验证记录真实模型数、三角形数、字节、哈希，保留原计划阻塞状态。此阶段不声明真实客户端登录或入场成功，不改数据库。

## P1-C7 真实导出结果

Map0(31,43) 的 G3D native probe 与普通 CASC Release 编译成功。真实输出 985 实例 = 685 direct + 2 WMO + 298 embedded；129 unique collision models（127 M2、2 WMO），36601 unique model triangles，其中 WMO 31389；701249 bytes，source 3575710 bytes。独立 Python 读回验证 source/registry/dir_bin/geometry 全部一致，原第二图块 315/88/9145 读回与 SHA256 完全不变。

| 本地验证文件 | SHA256 |
|---|---|
| dir_bin | 7299e9d6c4098c81fcb016b2e06de1b42b08aede8a8a83c04cdf8d6cda68c081 |
| registry.json | f18623b00d1991f5097b9ea162e2ba33109f59fdbf8ff723bdb7fd41a3d93c2e |

DB2 加密部分仍报告 CascLib 6002 / partial metadata（退出 3），仅以明确 dry_collision_exported=true 和独立读回来确认输出，不宣称完整 DB2。已存在目录和错误图块返回 1，普通非 G3D 模式返回 2，所有第三/第二产物哈希保持不变。原始 42 个缺失定义不重建，原只读计划阻塞1父项未修改。CASC C++ 2/2、Python43/43；无 native VMAP/MMAP 或正式入场权限。
