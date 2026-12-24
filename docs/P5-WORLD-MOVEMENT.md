# P5-A1 候选世界初始化及基础移动报文

## 目标、证据及边界

P4 已实现隔离的候选角色请求与完整列表编码，尚未验证正式 71619 登录、opcode 和信任材料。先实现无状态、可独立验证的报文 codec，不接入真实 World listener、不创建角色、不接受移动权限、不更新位置。P5-A1 只处理参考形状，不宣称与目标客户端实际一致。

依据 GPL-2.0-or-later 参考 ForeverCore/TrinityCore：
- [MovementPackets.cpp @719197e](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Packets/MovementPackets.cpp#L142-L212) 及 66–140（MovementInfo）、872–881（active mover）。
- [MovementInfo.h @719197e](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Entities/Object/MovementInfo.h#L25-L87) 明确 64 位 flags。
- [CharacterPackets.cpp @719197e](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Packets/CharacterPackets.cpp#L689-L696) 和 [CharacterPackets.h @719197e](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/game/Server/Packets/CharacterPackets.h#L547-L556) 确认 LoginVerifyWorld 为 24 bytes。
参考分支不是目标 build 的真实抓包，不能据此绑定正式 opcode；保留原项目署名。

## 候选 wire 合同

- LoginVerifyWorld：i32 map（>=0）、f32 x/y/z/orientation、u32 reason（原样保留），正好 24 bytes，小端；拒绝非有限值。不推断 map 可进、位置安全、reason 语义。
- SetActiveMover：复用已存在严格 128-bit packed GUID，非空且完整消费；此 GUID 只是请求，不是已授权角色。
- MovementInfo：packed GUID、u64 flags、u32 client time、4*f32 XYZO、f32 pitch、f32 step-up、u32 remove-forces count（必须 0）、u32 move index、f32 gravity modifier；跟随 9 个 MSB-first presence bits（standing object、transport、fall、spline、height-change failed、remote time valid、inertia、advanced flying、drive）。仅 fall bit 可非零，其余及 7 个 padding bit 必须零。业务未支持的可选结构全部拒绝而非忽略。
- 可选 fall：u32 fall time、f32 vertical speed、1 bit has direction + 7 位零 padding；方向存在则 f32 sin/cos/horizontal speed。只接受有限值；falling/falling-far flag 需要 fall 和方向，与已用参考写入形状一致。非 falling 允许无方向 fall time。不得从客户端 speed、gravity、time 或 flags 导出任何可信物理状态。
- 本地候选 allowlist 只含基础方向/走路 flags 0x1FF、fall flags 0x1800、touching-ground 0x80000000；未知/权限型 flags（including fly、waterwalk、disable collision）拒绝，不静默清除；互斥 forward/backward、strafe L/R、turn L/R、pitch up/down 拒绝（本地狭义候选输入约束，不宣称官方规则）。所有浮点必须 finite，不限制真实速度范围。完整消费，任何截断、额外字节、非规范 GUID、非零 padding 失败。读完的对象不带世界授权。

## 实施和验证

在 shared/Network 复用现有 GUID codec，新建纯函数 candidate movement packet；独立 C++ target、Python struct golden vectors，覆盖 basic、fall no direction、fall with direction、mask/unknown bits、截断每一字节、尾随、非有限值、零/伪造无效 GUID。LoginVerifyWorld 独立 24-byte golden，SetActiveMover 精确 GUID；全 protocol CTest 回归与 C++ lint。仅构建测试工具，未添加生产 handler、SQL 或配置迁移。

下一步须在正式 trust 和 71619 报文证据可用后才允许真实会话联机；移动需要经过已授权角色 scope、位置/碰撞/速度/时间服务端判定、状态同步单独设计。候选 codec 正确不能视为游戏世界可玩。

## P5-A1 验证

Win64 Release 专项 2/2（0.93 秒），独立 Python struct 输入 54/63/75 bytes（基础、无方向 fall、有方向 fall）均由 C++ 完整读取，初始化 24 bytes 逐字节匹配。拒绝每个截断前缀、尾随、无效 GUID、未知/矛盾 flags、非零 force count、8 个不支持的 presence bits、padding、NaN/Inf、fall 与方向不一致、非法 map。全协议 CTest 24/24（59.32 秒，包含临时隔离的 MySQL/TCP），C++ codestyle 通过。参考文件提交历史确认 Karrz1 (0b3aaea, fed11fd)；原始 GPL 来源保留。没有生产 opcode/handler，没有运行真实客户端认证。
