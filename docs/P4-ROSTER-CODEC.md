# P4-B5 候选角色列表成功报文（2026-12-24）

## 证据与范围

用户指定 ForeverCore GPL-2.0 参考 [CharacterPackets.cpp 719197e](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Packets/CharacterPackets.cpp)（CharacterInfoBasic 203–260、RestrictionAndMail 262–285、EnumCharactersResult 386–426），[CharacterPackets.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Packets/CharacterPackets.h)，[PacketUtilities Timestamp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Packets/PacketUtilities.h) 默认 i64。参考 opcode CMSG_ENUM_CHARACTERS 0x430014 / SMSG_ENUM_CHARACTERS_RESULT 0x450018，来源 [Opcodes.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Protocol/Opcodes.h)，不是目标 71619 已验证 opcode，不注册生产 profile。参考姓名/超区配置注释来自 70009，另有其他版本行为；不复制参考 SaveVersion 强制提高的 workaround。

P4-B4 已真实验证合成 TCP 到只读角色库，但库仅摘要字段，不能将摘要冒充成功列表。先实现独立完整字段的 candidate encoder（realm-local active records only）和独立 golden 向量；不得连接到真实客户端/生产 handler，也不根据空值填造实际装备、位置、权限或条件。未知 regionwide/Warband/mails 暂不支持，必须显式确认为空，非空拒绝。

## 实施布局

- 复用 ModernGuid / packed GUID 与严格 UTF8 文本初始验证（name 1..63 byte，surname 0..63 byte，NUL/非法 UTF8 拒绝），用 bounded writer little-endian、MSB-first bits、显式零 padding。总 payload 小于 NormalPayloadLimit-OpcodeBytes，单列表最多64、本地 customization 每角色最多250，累计超过帧上限拒绝，不截断。
- Header：success=1、realmless=0、deleted=0、ignore-new-player-restrictions=0（禁用未经证实绕过）、new-player/newcomer/trial/lapsed 由输入明确设置；optional classDisableMask bit、force-sort bit；随后 u32 本地角色数、regionwide0、i32 max level、u32 raceUnlock/conditional/raceLimit/warband0 count，optional class-disable-mask u32。RaceUnlock: race i8, class count u32, class i8/achievement u32/3 flags+pad, race 7 flags+pad；conditional 两 i32；race limit 两 i8。regionwide/warband 只有调用者确认没有时为零。
- CharacterEntry 明确输入 virtual realm (与 WorldIdentity.RealmAddress 匹配)、guid、listPos u16、race/sex/class u8、spec i16、custom count u32、level u8、map/zone i32、3 finite float位置、guild member u64、guild packed GUID（允许空）、4 u32 flags、cantLogin u8、3 pet u32；19 visual slot 各 2*u32+2*u8+2*u32+i32+u8；i32 saveVersion raw、2*i64 timestamps、i32 last-login version、5*i32 tabard、2*u32 professions、i32 season、u32 override screen/realm queue、i32 superDistrict（明确有效目录值，不等于 contentSet）、每项 customization 2*u32；name 6bit/surname 6bit/firstLogin/realmInfoFound/isRealmOffline 三位，再 pad 及 UTF8 bytes。
- Restriction：boost/rpeAvailable 位和 pad，u32 restriction flags / mail count=0 / mail type count=0 / noRpeReason。若明确有邮件、regionwide 或 Warband 等未支持数据，失败而非伪装为空。输入所有字段为显式测试快照；仅摘要 repository 无法构建完整快照，仍保持生产 unavailable。
- 复用 WorldIdentity 约束 realm，不接受无效 scope/跨 realm；拒绝重复 GUID/重复 list slot 或重复 customization option、无效 GUID、负地图/区域、非有限坐标、零/超过 maxLevel、非法名或超限。所有限制为本地安全边界而非已确认真实客户端规则。

## 验收

用 C++ 与独立 Python struct/bit 向量交叉验证空成功、本地单条完整记录（19 slots、非零 flags、timestamp、surname、custom、race/class unlock）、optional mask；坏 identity/realm/GUID/名字/浮点/重复/超限/非空未支持领域拒绝；原有20项协议回归。不把 candidate 输出接入 listener、不给实际客户端宣称成功。后续设计持久化完整角色元数据与条件权限，待合法正式 trust 和真实 opcode/布局证据后才允许实际成功列表。

## P4-B5 实测

Win64 独立候选编码成功。空成功 30 bytes、完整一条 691 bytes（19 slots、两项 customization、姓名 UTF8、guild GUID、非零 flags/64-bit times、race/class unlock、optional mask）与独立 Python struct/bit 向量逐字节一致。拒绝不完整快照、坏身份/Realm/GUID、重复 slot/option、非法 UTF8、负地图、非有限坐标、非空 mail/unsupported sections、超64记录与超帧；共享 UTF8 校验用于原 create decode/roster DB 读取。专项 3/3（0.12s），受影响 repo/World/bnetserver 编译及全量 22/22（67.77s，独立临时 MySQL/TCP 回归），C++ 样式通过。候选编码未接入 listener，正式 71619 opcode、真实 trust 和完整 DB snap 未验证。
