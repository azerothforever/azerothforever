# P4-B2 已认证 World 身份交接与角色列表边界（2026-12-24）

## 为什么现在做

P3 合成真实 TCP 已验证 durable grant 只能消费一次，但 ModernWorldAuthGate 目前只接收 key 和签名通知，ModernWorldConnection 的 handler 仅收到 plaintext。P4 角色列表不能使用未经认证的 client account ID、全局固定账号或任意 GUID 查询。下一步先把授权绑定移交到会话中，仅在签名状态与 ACK 成功之后供 handler 使用。正式 World trust 缺失，继续禁止生产 join/正式客户端连接。

## 设计

1. 在共享 Realms/Network 中定义纯值 WorldIdentity（BnetAccount u64、GameAccount u32、RealmAddress u32、GameRegion u32、Build/PlatformType/ClientArch/ClientType u32），字段与现有 WorldGrantBinding 完全一致；共享严格身份字段合法性函数，复用现有 build 71619/Win/x64/WoW 或 WoWC/非零账号和地区规则。该值本身不证明身份；DB binding 只是候选范围。现有仓库 API 通过同类型别名维持，不改变 schema/授权 SQL。
2. VerifiedWorldAuth 只能由显式 verifier 在真实或合成合法 proof/消费成功后构造，要求身份值而非可空默认账号。Gate 另校验 realm packed address 与已解码 wire region/site/realm 一致（GameRegion 单独，不与 wire region 混淆）。verifier 失败或地址不匹配时关闭。在 AwaitAck 仅内部保存身份；GetIdentity 只在 Encrypted 状态返回值；失败/Close 清空，禁止未 ACK、错误 ACK、取消/回放泄露。
3. 修改 ModernWorldConnection Handler 传入复制的已认证身份 + 已通过 GCM 的 plaintext；既有 IO/worker 生命周期保留。不允许在 handler 同步访问 DB。更新合成 verifier（预定义明确测试值）和数据库真实双连接 verifier（直接使用成功消费的绑定）。生产未开放。
4. 之后只读 roster 另设有界 repository 接口，查询从真实已认证 GameAccount/Realm 身份取得，不接受网络指定账户，默认拒绝跨账号；仅隔离 synthetic DB fixture，需单独开发设计后才实施。角色创建/成功列表、移动等尚未具备实际 71619 支持，保留明确状态。

## 验收

- Gate 独立测试：GetIdentity 在 challenge/await/session pending/错误 ACK/closed 均不可见，成功 ACK 后精确全字段；verifier 返回零 account、错误 realm、build/variant 拒绝。原有签名/GCM/重放/超时仍通过。
- 真实 loopback 测试：明文/pre-ACK 不触发 handler，唯一持久 grant 成功连接收到与 DB binding 完全一致的身份，两个不同合成账号不得共享状态，失败或 replay 不调用 handler；原有 20 项完整协议回归。
- 只测试独立临时 MySQL，不读取/写入用户数据库、不创建 production signer、不绕过认证。

## P4-B2 实测结果

共享 WorldIdentity 值与严格验证复用，VerifiedWorldAuth 提供完整身份；gate 只在 Encrypted 后返回复制值，Close/失败清除。TCP handler 必须匹配预期已认证身份；数据库合成双连接唯一胜者精确使用被消费的 DB binding。独立测试覆盖两个账号/两 gate、无 ACK 不可见、错误 realm、零账号、错误 region/build/variant、失败 ACK/回放清除。Win64 受影响 World gate、connection、repository、bnetserver 全部编译通过，C++ codestyle 通过；全量 20/20（55.02 秒）含独立临时 MySQL。未开启生产 World join 或实际客户端登录。
