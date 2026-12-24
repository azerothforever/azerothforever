# P5-B2 世界入场候选位置与本地地形双重核验

## 目标与依赖

P5-B1 只读取精确 owner/GUID 位置，P5-A1 编码候选初始化。P4-A5/P1-B3 已有少量实际 71619 source ADT 与 native MAPS 核验点，并有 WDT root manifest；两个多层图块没有 native MAPS，1 个旧位置与地表相差明显。此阶段把两类候选数据结合为独立、只读预检，不开放正式登录、碰撞或地图进入权限，不发生产成功报文。

## 数据合同与边界

- 将现有位置明确纯值结构移动至 shared/Network（保留 repository API alias），包含完整 WorldIdentity、128-bit GUID、map、XYZO、revision。入场预检输入由认证后调用方提供 identity、已解码 PlayerLoginRequest、持久化候选；严格匹配所有身份字段及 GUID、build、revision>0、map>=0、有限坐标，拒绝 RPE 分支（参考未证实）。
- TerrainEvidence 输入只由本地验证流程填充：build71619、map、tileX/tileY、WDT与 root ADT FileDataID、与保存位置精确一致的 X/Y、source ADT 高度/area/hole、native MAPS 高度/area/hole。tile 与 (floor(32-Y/533.33333),floor(32-X/533.33333)) 一致，0..63；WDT/root 非零。当前证据只来自 inventory 与现有严格 source/native 路径；纯函数不把传入值当可信来源，正式场景仍须从可信加载器获取。
- 明确有限值、source/native 面积一致、hole 均 false、源/原生高度差 <0.05、保存 Z 与 source 高度差 <=1.0（沿用 P4-A5 几何候选门槛）；不自动修位置，不猜测海拔、室内、船只或地下位置。不把符合几何门槛当作可走、可游泳或正式权限。缺任一证据返回 evidence unavailable；不同角色、不同位置/地图/版本/图块、洞、数据冲突、差值过大均拒绝。返回明确分级结果，唯有 CandidateGeometryMatch 表示几何候选匹配，绝不是进入世界成功，不编码或发送实际成功响应。
- C++ 纯函数独立 CTest，合成 wrong identity/GUID/revision/build/map/tile/point、缺证据、NaN、hole、area、native delta、Z mismatch、RPE；独立 Python 使用实际 P4-A5 结果中的 8 个 source points 和现有 5 个 native points，分别检查纯函数分类。真实数据只读、输出 aggregate，局部证据和客户端资产不提交。

## 风险、迁移及验收

不新增 SQL，不修改客户端、正式 world listener、legacy runtime；查询仅由本地 probe 证据驱动。必须保留 Map DB2 加密不可读、缺 native 图块和旧高度不符的限制。编译目标及全协议 CTest，C++ lint；记录真实 8 点与每类结果数量，缺数据不能默认匹配。后续场景加载、VMAP/MMAP 碰撞及权限规则继续严格独立验收。

## P5-B2 实测

Win64 Release 候选入场分类专项 1/1（0.04 秒），CASC 原生 2/2、全 Python CASC 28/28、全协议 CTest 25/25（57.63 秒，隔离 MySQL 38.88 秒后正常停止），C++ codestyle 全通过。实际 8 个源 ADT 开局候选点重新取证，5 个有独立 native MAPS 精确高度/区域/洞验证，C++ 和独立 Python 分类 5 个 CandidateGeometryMatch；3 个证据不足 EvidenceUnavailable，其中 1 个旧保存高度与源地表差明显（保留差值，不自动修正），绝不默认匹配。真实 native 高度与 area 来自实际 native runtime stdout，独立 Python MAPS 解析仍对照。无正式入场授权、生产报文或客户端修改。
