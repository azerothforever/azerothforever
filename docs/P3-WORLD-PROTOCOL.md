# P3 — 现代 Realm/World 协议迁移与验收设计

## 公开参考、差异与安全边界

固定参考 `Karrz1/ForeverCore@719197e` 的 `src/server/game/Server/WorldSocket.h/.cpp`、`src/server/game/Server/Packets/AuthenticationPackets.h/.cpp`、`src/common/Cryptography/Authentication/WorldPacketCrypt.h/.cpp`、`src/server/game/Server/Protocol/{Opcodes.h,ClassicOpcodes.cpp,ClassicClientOpcodes.inc}`、`src/server/proto/RealmList/RealmList.proto`。参考 build 71542 不是目标 71619，不能假定映射兼容或将旧版 12340/参考编号冒充目标。现有 AzerothCore legacy realm/world transport 与 modern 完全不同，逐步独立建现代帧与服务状态，再接入 existing core gameplay。

**不沿用参考中的 SkipBuildAuthKeyCheck 选项，也不复制/使用公开仓库内置私有签名密钥或不属于本项目的证书/密钥。** 合法授权的目标 build variant auth 凭据与世界服签名/信任配置必须明确；未提供时目标连接 fail closed，记录待验证，不修改真实客户端二进制、证书验证、签名检查或跳过 HMAC。开发使用自主生成测试 key 和合成协议 fixture，不冒充官方服务或真实账号。现有数据和客户端只读，P2 实际客户端未验证前不宣称可游玩。

## P3-A：现代 world 帧（独立回归后接入 core）

- 参考双向初始化文本 `WORLD OF WARCRAFT CONNECTION - SERVER TO CLIENT - V2
` / `... CLIENT TO SERVER - V2
`，精确字节及有限长度，严格顺序/期限，不能混用旧 2/4-byte legacy header。
- header **16 byte** = uint32 little-endian Size + 12-byte GCM Tag；Size 包含 4 byte little-endian opcode/ciphertext 前缀。参考普通合法 Size >=4 且 <0x10000，特定 modern hotfix 大包 <0x100000。生产 pre-auth 始终普通上限，分片完整消费/连接合包逐帧、安全越界拒绝、有界 buffer；不通过未验证 ciphertext 的 opcode 决定是否接收任意大包。先 implemented envelope parser，可返回 ciphertext/12-byte tag；仅明确 pre-auth 阶段允许 zero tag 的明文 opcode（参考发送前未初始化 crypt tag 置零）。
- 加密状态独立基于 OpenSSL AES-256-GCM，12-byte tag、12-byte IV（uint64 directional counter LE + uint32 direction magic LE；参考 CLNT 0x544E4C43 与 SRVR 0x52565253）。参考计数器每完整有效 pre-auth/encrypted 包推进；收到 tag 校验失败，绝不把解密出来的任何明文字节交给 opcode/handler，关闭连接；禁止重放/计数溢出/重复初始化/跳过 tag。生成及验证用 EVP GCM 官方 primitives；只用合成 key、独立 fixture 和本地测试。Encrypted ACK 只在经过真实 auth 发送签名加密状态通知后、一次有效转移，测试异常提前/重复 ACK 拒绝。

## P2-D / P3-B：Realm 访问与 join grant

真实已认证 BNet v2 session 后，GameUtilities realm 查询只返回本地账号有权访问的授权游戏账号；`RealmList.proto` 参考 ClientInformation 包含 uint32 build、platform/type/clientArch/secret 等，须严格本地 target build 71619/variant 且检查合成/真实合法数据。RealmListTicketIdentity gameAccountID fixed32、region uint32；RealmEntry version/build 和 realm 地址具体结构以参考 schema 为准，不能假造已开启可达 realm。

`RealmJoinTicket` JSON 字段是 gameAccount string、platform/type/clientArch fixed32，非独立可用明文密码。服务端生成本项目随机短期一次性 join grant/实际 reference 所需 DB session 材料，绑定真实 local bnet/game id、realm id、build/variant 和当前账号权限，保护客户端 secret；跨 Bnet/world 进程用事务存储/原子消费，独立于 web ticket 和旧 Grunt session_key。缺凭据、错误 realm/build、停服、禁用/ban/lock、过期/重放均拒绝，测试授权边界；先在隔离 MySQL 合成账号用 prepared queries 实测，不写现有生产 DB。

## P3-C：World 认证与合法加密状态

- `AuthChallenge` wire reference DosChallenge[8×u32] + random Challenge[32] + u8 DosZeroBits；`AuthSession` DosResponse、RegionID/BattlegroupID/RealmID、LocalChallenge[32]、Digest[24]、bit UseIPv6、u32 RealmJoinTicket size 后 JSON 字节，严格剩余长度，不能截断不完整票据。`AuthContinuedSession` 对额外 world connection 另有 challenge、24-byte proof、key/realm address，不能复用未经认证 session。
- 严格验证 authorized game account / join grant / target build+variant / realm matching / enabled+bans、参考 HMAC-SHA512 digest 截断24字节恒定时间验证，未知 target key 缺失时返回 BadVersion/Denial，不跳过校验；明确独立测试 key fixtures 与生产合法配置分离，不含任何真实 private key。只有成功 proof 后才用参考派生结构生成会话/加密 key；采用实际 HMAC/EVP 安全原语，清理并限制重放。
- `EnterEncryptedMode` reference region group、署名、enabled bit，需要合法配置签名 key、密码学完整性及客户端合法信任；**不**照搬参考私钥。独立本地签名/校验 fixture 非目标客户端通过；真实目标仅有合法 trust 时才开启加密会话，然后一次 ACK 转移，再接受 authorized opcode。

## P3-D/E：build-pinned opcode 与角色

参考 3-byte 值以 uint32 wire 编号传输，例 `CMSG_AUTH_SESSION=0x440001`、`SMSG_AUTH_CHALLENGE=0x4C0000`、`CMSG_ENTER_ENCRYPTED_MODE_ACK=0x440005`、`CMSG_ENUM_CHARACTERS=0x430014` 为参考值，**非已证实 71619 值**。参考 ClassicOpcodes 依多个 build 插入/移除/组 shift，避免盲目沿用或未知 build fallback. 单独记录 target 71619 经授权真实客户端/公开合法证据校验的显式双向表、payload shape、GUID 与 UpdateFields。未覆盖/不明 opcode 关闭或无状态拒绝，禁止 unknown opcode 普遍映射或跳过认证。先验证 auth/keepalive、角色枚举、角色创建、进入 world，随后地图和移动/对象更新 (P4)，保留 P1 现代全图与 DB2 路径。每个实现片段必须实际测试，最终真实 71619 本地连接、合法信任、角色列表与进世界验收方可标记可玩。

## P3-A1 验证（2026-12-24）

已实现方向明确的 V2 greeting 与 16-byte frame parser：4 字节小端长度、12 字节 tag、普通 payload 上限、完整/不完整/非法状态。明文状态必须零 tag，密文状态绝不解析 opcode 或自动降级。Windows Release 编译通过；测试覆盖每个切片边界、greeting 与帧合包、多帧合包、零/超长/最大尺寸、错误方向、非零明文 tag、密文零 tag 不降级。完整协议回归 10/10（31.63 秒）。此阶段仅解析帧；尚未加入 AES-GCM、真实 build 密钥、world session 或客户端连接。

## P3-A2 验证（2026-12-24）

已实现独立、单方向 AES-256-GCM record cipher，nonce 为 LE64 counter + CLNT/SRVR，tag 为 12 字节，输入是完整 opcode/payload。显式选 seal/open 模式；计数器不可回绕；失败立即清除 key 与未验证明文，stream 永久失效。必须由后续合法认证状态机提供真实协商 key 与已传输/接收的明文计数，不能重复初始化相同 key/direction/counter。使用 Python cryptography AESGCM 独立合成向量验证双方方向和 counter=3，OpenSSL 原生测试覆盖成功加解密、递增、重放、错误方向/计数/key、篡改、长度及溢出拒绝。全量协议回归 11/11（39.64 秒），随后 final 临时缓冲区与最大负载专项复测 1/1（0.03 秒）。仅合成密钥，尚未验证真实 71619 world auth、合法 key 或客户端登录；不得启用参考中的安全绕过。
