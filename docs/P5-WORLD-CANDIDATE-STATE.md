# P5-C1 现代角色候选运动状态机

## 目标与边界
P5-A1 已有候选初始化、ActiveMover 与 MovementInfo codec，P5-B3 已验证八个出生位置局部几何。本步连接纯值与既有 codec，在隔离单元测试中验证状态流。它不认证账户、不监听真实客户端、不授予入场/移动权限、不持久化或广播，不构造未证实的真实 opcode。

## 设计
- 每个实验实例由调用方显式给定已验证 WorldIdentity。初始为空；Initialize 仅允许一次成功，复用 AssessWorldEntryLocalGeometry，要求 CandidateLocalGeometryMatch。精确复制可信位置快照（完整身份、GUID、map、XYZO、revision）；调用既有 EncodeWorldInitialization 得到 24 字节候选，不持久化或发送；reason 仅来自测试调用方，不假定实际客户端语义。
- ActiveMover 接受原始候选 payload，复用 DecodeActiveMover，必须在初始化后、当前可信保存快照与已绑定快照完全一致且调用 identity 一致，GUID 必须完全匹配。只允许一次成功；错误/重复/过期不改变状态。
- Observe 接受 MovementInfo 候选原始 payload，复用已有严格 codec（未知 flags、未支持字段、非有限值均拒绝）。要求 ActiveMover 已选中、身份与可信位置快照未改、GUID 一致，XY 落在与 WDT 相同的 64x64 网格。Z 仅有限值，不推测正式高度或速度限制。
- 首个格式有效、scope 一致的候选可观察任意 u32 time/index；之后二者必须同时严格递增，重复/逆序/回卷均拒绝。本阶段不猜客户端回卷，我方也不重置已绑定会话；需要新实验实例。只有格式有效且身份匹配、网格有效的观察才推进序列；不改变已绑定位置。与保存 XYZO 完全相同返回 StationaryObservation，其他返回 PositionNeedsEvidence，绝不是位置批准或移动执行。即使只是转向也不宣称已授权。
- 后续独立证明服务端物理、逐点局部几何与真实更新包后，才考虑权威运动；禁止将候选分类接入生产权限。

## 依赖、迁移、风险与验收
复用 shared/Network 现有模块，无新依赖/SQL/数据库/监听器；新增独立 CTest 目标与文档。错误路径不得推进状态。测试初始/未选择 mover、重复、scope 与 revision 不符、位置与 GUID 不符、错误几何、非法/截断/尾随/未知 flags、NaN/out-of-grid、序列重复/逆序/回卷与数据不变；测试候选 24 字节匹配、两类观察和拒绝后可继续。运行现有移动 codec 和入场专项回归，C++ 规范及 diff check。真实客户端登录或游戏玩法不属于本步验收。

## 实测结果

2026-12-24 Win64 Release：新状态机与原移动/独立 Python golden/入场候选四项 CTest 4/4（0.15s），非数据库全协议回归 25/25（18.49s，显式排除 MySQL fixture），C++ codestyle 通过。合成 24-byte 初始化逐字节匹配；54-byte movement fixture 中 0/0 首次观察、重复/逆序/回卷拒绝，位置变化/转向仅标记待证据。错误身份/保存位置/revision/mover/flags/网格及无局部导航等被拒；拒绝后有效观察可继续，保存位置不变。未执行真实客户端登录，未接入生产 handler 或分配权威游戏状态。
