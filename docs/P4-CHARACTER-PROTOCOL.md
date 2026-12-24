# P4-B1 现代角色报文边界（2026-12-24）

## 范围与证据

目标仍是 wowf cn 1.60.1.71619。参考用户指定 GPL-2.0 [ForeverCore 719197e CharacterPackets.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Packets/CharacterPackets.cpp)、
[CharacterPackets.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Packets/CharacterPackets.h)、
[ObjectGuid.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Entities/Object/ObjectGuid.cpp)（TrinityCore / Karrz1）。参考创建包注释来自 70009；参考分支版本并非目标 71619。此处只做独立合成协议形状验证，不宣称已捕获真实客户端流量或验证任何 opcode。

- 128-bit GUID：低 64 位再高 64 位，两个字节 little-endian presence mask，按位序追加非零字节。独立 byte-array 结构，不改变旧 ObjectGuid。空值 mask=0；对非规范载荷（mask 非空但无最高字节、set bit 载荷为零、长度不足）保守拒绝；包内读取消费长度由 mask 决定。
- 限长读器：MSB-first 位字段；对齐必须显式核对零 padding；字节字段 little-endian；截断、额外尾部拒绝。独立工具不依赖旧 WorldPacket 的隐式对齐行为。
- 角色列表请求在参考中无 payload；仅空输入可通过结构检查。编码失败/不可用结果（10 个 flag 全零，7 个 32-bit 字段均为零；不假装账户列表成功）；成功列表及权限须后续实现。
- 角色创建请求：3 字节 bit 区（6 名字长度、template flag、trial/NPE/hardcore flags、2 未知位、6 姓氏长度，6 padding），随后 race/class/sex 各 u8、custom count u32、未知 i32、season i32、按字节长度名字和姓氏、可选 template i32、每个 customization 两个 u32。保留未知值，不猜含义；最多 250 个自定义项，不接受重复 option ID；解码只表示结构，不决定合法种族职业、可玩标志、账号权限、合法名字或生成角色。保留原始 wire 顺序。
- 玩家登录请求：packed GUID、浮点 FarClip、1 bit RPE、7 zero padding，拒绝空或非规范 GUID、非有限或负距离。GUID 只为请求参数，不能当登录授权。
- 不引入新的依赖、不绑定 opcode、不接入现代 listener/legacy gameplay，不写 DB，不标记实际登录成功。

## 验收

C++ 独立合成向量检查精确 bytes、稀疏/全量/空 GUID、截断和非规范 GUID、名字与姓氏长度、全部 flags、未知 field 保留、optional template、重复 option/超限、尾部/非零 padding、玩家登录的 NaN 和空 GUID、列表失败帧确切长度和内容。保留全部已存在协议回归。下一步用合法目标协议证据确认 opcode、正式授权、角色数据规则和只读账号 roster；正式 trust 未解决前禁用实际调用。

## P4-B1 结果

Win64 Release 独立测试 1/1（0.02 秒），包含精确 128-bit GUID、创建及登录向量、逐字节截断、重复外观选项、超限、非零 padding、NaN、空 GUID、尾部和拒绝列表的完整结构。全协议回归 20/20（54.20 秒），独立合成 MySQL 正常停止。仓库 C++ 样式检查通过（顺带移除已有 CMake 多余空行）。无正式 opcode、真实客户端或角色持久化声明。
