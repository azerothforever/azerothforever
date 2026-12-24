# P3-C1 — 现代 World 认证包、有界握手状态与独立合成验收

## 参考与必须遵守的边界

固定公开参考 `Karrz1/ForeverCore@719197e` 的 `src/server/game/Server/Packets/AuthenticationPackets.h/.cpp` 中 AuthChallenge::Write 与 AuthSession::Read、及现有本项目 P3-A1/A2 World V2 帧和 AES-256-GCM。参考 build 71542，目标 71619 的实际 opcode/认证材料及客户端信任尚未验证。**本实现只提供严格 codec 和必须注入合法验证器的握手框架。没有默认验证器、没有生产 synthetic key、没有参考私钥、没有 skip-key/跳过签名/客户端 patch；World join 仍拒绝。** 仅测试使用本地生成合成 key、独立 HMAC/签名证明，不冒充实际客户端认证格式。

## 1. 严格 packet codec

- AuthChallenge payload 是 8×uint32 DDoS challenge（32 byte）+ 32-byte server Challenge + 1-byte DosZeroBits，总 65 byte。明确 LE，OpenSSL RAND_bytes 独立随机 challenge，失败即关闭。DosZeroBits 由授权验证器策略提供并限制上界；测试可采用合成 proof，不将 DoS challenge 本身当作身份认证。
- AuthSession payload：uint64 DosResponse LE，uint32 RegionID、BattlegroupID、RealmID LE，32-byte LocalChallenge、24-byte Digest、1 bit UseIPv6（MSB bit，剩余 padding 必须为零）、uint32 RealmJoinTicketSize LE，之后恰好指定字节。固定前缀 81 byte；ticket opaque、非空、≤1024 byte，禁止参考的截断容忍；48/64 等错误字段长度、歧义尾随、错位、region/site/id 不符合 packed realm 地址范围即拒绝。不猜测缺失字段或将 ticket 内容当作可信 identity。请求 view 借用输入，不直接记录 raw ticket/proof。
- 新增 `EncodePlaintextFrame` 仅能生成 16-byte header（size LE + zero tag）、4-byte LE opcode+payload，使用已存在 NormalPayloadLimit；不能自动检测/降级密文。opcode 由调用者显式提供，测试值不作为目标版本证明。

## 2. 连接握手 gate（不启动正式 worldserver）

- 构造必须显式提供非空授权验证器及不同的 challenge/authSession/encryptedMode/ack opcode；生产缺合法支持时不创建 gate/不监听。每条连接独立对象，不可复制/重置。
- 等待精确 Client V2 greeting；单帧输入由 transport 严格切分、不得截断/吞合包。成功后生成并发送一次随机 challenge。等待唯一合法 plaintext AuthSession envelope；解析严格后，授权验证器必须校验当前会话真实 one-time grant、账号/realm/build/variant、client proof 及本次 server nonce，并返回独立新 record key 与由合法签名方产生的 encrypted-mode 通知 payload。失败/异常/重复/错 opcode/空 key/空签名通知全部关闭。框架不从 raw ticket 直接取 key，不把合成 proof 格式当成 Blizzard 登录协议。
- 仅在成功验证后发一条 plaintext EnterEncryptedMode 通知，此时尚未允许任何游戏帧；只接受唯一对应 plaintext ACK（无 payload、zero tag），真实 ACK 后按本连接已发/已收的 plaintext 帧数量（challenge + notice / auth + ack）初始化 P3-A2 directional counters。异常 ACK/重复 ACK/任何前置 encrypted frame 都关闭。AES-GCM authenticated plaintext 只有 tag 校验通过才返回，重放/篡改/方向错误关闭，失败销毁 key，不允许降级、重新初始化已用 key。暂不分发任何 legacy gameplay packet。
- 测试专用 verifier：使用 CSPRNG 生成本地独立一次性 grant/proof key 和签名 key，绑定 server nonce、client nonce、明确 realm 和 ticket，实际 HMAC 验证、常量时间比较及独立验签，消费成功后拒绝重用。与真实客户端信任完全分离，不提交合成私钥/真实 key，不把测试 verifier 放进生产入口。
- 后续真实 TCP transport 使用已存在帧 parser 模型，限制 exact read、超时、最大帧和连接数。不把现有 bnetserver 的空/离线 RealmJoin 打开，直到有授权的 build-specific key/合法签名信任、一次性持久 grant 及真实 71619 验证。

## 3. 验收

原生 fixture 独立字节构造校验挑战 65 byte、AuthSession 81+ticket、LE 与 MSB bit、空/过大/截断/尾随/非零 padding/非法 realm；明确状态机检查错 greeting、错序/重放/错误 proof/错误 realm/异常签名、未 ACK 不允许 encrypted；使用合成 HMAC 和 Ed25519 确认真实正反向 AES-GCM 计数与独立验签，而非 mock always-true。记录真实测试数量、编译日志与安全边界。正式客户端实际成功仍要单独验收。


## P3-C1 实际验证（2026-12-24）

Win64 Release 原生编译 `ModernWorldAuthPacket` 与 `ModernWorldAuthGate` 成功。独立字节 fixture 确认 challenge 65-byte，AuthSession 固定81+ticket、LE 字段和 MSB bit、截断/尾随/错误 realm/空与超大 ticket 拒绝。真实 OpenSSL 运行期 CSPRNG synthetic grant、HMAC-SHA256 proof 与实际 Ed25519 公钥独立验签，校验错 proof/realm、一次性 grant 重用，签名后正确 ACK 才启用两方向 AES-GCM counter=2；加密重放与前置加密、非法 ACK 关闭。无默认 verifier、没有正式签名密钥或 WorldJoin 打开。全量 Windows CTest **18/18**（60.10 秒），World gate 专项 0.07 秒。独立 TCP transport 下一阶段，正式客户端仍未验证。
