# P3-B / C3 — 现代 World 一次性授权持久化边界

## 范围

在真实 World trust 通过验证以前，`RealmJoin` 始终 NOT_PERMITTED，独立 bnetserver 不发放 World grant，正式 worldserver 不启用现代网络入口。本阶段只实现可验证的跨服务授权持久化，隔离数据库使用合成 identity/realm/variant。以后必须由合法的 BNet authenticated selection + 实际 World readiness + 用户授权的真实 client build/variant key 与签名信任共同授权签发；World verifier 先用真实协议对本次 server/client challenge 验证 proof，之后才原子消费。**不把本地合成 grant 的 wire 格式冒充正式客户端 RealmJoinTicket，不存储/复制任何已有私钥、参考 key 或绕过安全验证。**

## Schema 与 repository

- 增量 `2026_12_24_02.sql` 表 `forever_world_join_grant`：digest binary32 主键（随机 160-bit opaque WG- token 的 SHA256；token 明文只由签发者返回），BNet account、game account、realm packed address、准确 build71619、platformType/arch/type FourCC（Win/x64、WoW 或 WoWC 严格区分）；UTC issued/expires/consumed/revoked，期限固定30秒且 SQL CHECK ≤30秒。通过外键绑定显式现代 account/game mapping 与 modern realm，不使用 legacy session key 或 plaintext 密码；无默认记录。已删除映射/账号/realm 的 grant 级联清理。
- 复用独立 MySQL repository 的连接、线程初始化、mutex、prepared statements/时间与 random token 实现。新增显式 World schema prepare-only 验证（当前 bnetserver 不需要调用并不自动迁移）；World 数据库账号只需 SELECT 账号/映射/Realm/legacy ban 与 grant 表 SELECT/INSERT/UPDATE/DELETE，grant 清理仅自身到期数据。
- `IssueWorldGrant(binding)` 是内部存储操作，不是 BNet RPC。只在调用方已做真实安全性与 readiness 策略后才允许调用；当前唯一调用者是隔离测试。SQL INSERT..SELECT 校验 active BNet、game id 真正关联、legacy lock/country/ban、realm game region 与 game region 相同、build=71619，variant 精确已知，不使用动态 SQL 参数。过期清理有界，CSPRNG 生成 token，digest-only、唯一约束罕见碰撞可用新 token 重试。
- `LookupWorldGrant(token)` 仅返回仍未消费、未撤销、未过期且绑定身份/realm 仍有权的元数据；该结果只是 proof 验证输入，不是授权。调用方证明合法，并提供完整 expected binding 后，`ConsumeWorldGrant(token, expected)` 使用一次 conditional UPDATE JOIN（同一行，完整 binding + 当前权限 + expiry + unused）原子更新，affected rows 必须恰好1；不自动重试失效事务、不将错误当成功、并发连接最多一成功。明确 `RevokeWorldGrant` 后不可消费。未验证的 World proof 不应调用 Consume，不能仅凭 token 进入 World。
- 不在 DB 存储任何真实 build auth key、客户端或服务器 join secret、session AES key；跨服务真实 key 协商和合法保护方案另验。当前只实现可测试的绑定和原子消费模块，不开生产 issuer/World listener。

## 验收

隔离 MySQL 8.4.13 schema 两次应用且 legacy 无变化、没有默认 grant。使用明确的合成现代账号与 realm：有效签发/lookup/消费、错误 expected binding/region/realm/build/variant、未知或被禁用账号/被 ban/locked 游戏账号、撤销和已到期拒绝；两个实际 repository 连接并发消费相同 grant 恰好一成功，表中只保存 digest，级联清理；错误 proof 仅由 synthetic gate 测试，不宣称真实 WoW 已认证。完整协议回归后才提交与推送。下一步将实际合法 verifier 和 World readiness 连接到真实 BNet RealmJoin（仍需用户授权真实认证材料）。


## P3-C3 实际验证（2026-12-24）

已新增 migration `2026_12_24_02.sql`、`WorldGrantBinding` 与 ModernAuthRepository 的独立 prepare-only schema 校验、Issue/Lookup/Consume/Revoke。仅摘要、30秒、严格目标 build/variant、绑定当前 BNet/游戏授权与显式 realm-region。消费是带完整 expected binding、当前授权和时间条件的一条原子 prepared UPDATE，affected=1 才返回成功；不缓存或自动重试。生产 bnetserver 不调用这些方法，也不需要 World grant 表权限；RealmJoin 仍拒绝。

隔离 MySQL 8.4.13：迁移两次，合成账号/Realm、错 build/variant/region/realm/owner、游戏封禁/锁定及禁用账号拒绝；已过期和禁用行即便存在也不可 lookup/consume；正确授权 grant 两实际独立连接可见，错误 expected type 不能消费，两独立连接并发正确消费恰好一个成功，拒绝重放与撤销，验证 digest 固定32字节、级联清理。没有保存任一 proof key、session key 或正式客户端信任材料。真实 TCP 和数据库专项 2/2（52.70秒），完整 CTest 19/19（52.53秒），两次 standalone Realm/TLS fixture 仍通过，隔离 DB 已停止。下一步合成端到端绑定的 proof→consume→gate 验证与实际游戏数据管线。

## P3-C3b 合成持久授权与 TCP gate 集成设计

仅当独立协议测试同时启用 World cipher 与隔离 MySQL 时，测试程序新增显式 --database 模式。使用同一临时 MySQL 实例、两个独立 repository/两条 loopback TCP listener，合法测试账户绑定到唯一 realm address，运行期随机 synthetic HMAC secret 与 Ed25519 signer（不存入 DB、不用于真实客户端）。客户端按 TCP challenge 提供绑定 transcript proof；verifier 首先比对 wire region/site/realm 与 expected packed address、验证合成 proof，然后 lookup 完整 binding、并发 rendezvous，最后 atomic consume。错误 proof/realm 不消耗；两条已验证连接竞争同一 grant 仅一条取得签名通知及后续 ACK+GCM echo。验证失败连接不得获得 gameplay dispatch，重复使用拒绝，数据库 consumed 总数与签名成功数一致。保留现有无 DB 的 TCP 回归；测试不暴露真实 RealmJoin，不修改安全流程，不启动实际客户端或用户数据库。

### C3b 实测（2026-12-24）

隔离 MySQL 8.4.13 原生 fixture 与两条真实独立 localhost TCP 连接联调成功。错误 proof 与错误 wire realm 不消费授权；两条正确 proof 均完成 lookup 后同步竞争，只有一条获得有效 Ed25519 签名、ACK、双向 AES-GCM echo；新 challenge 上重新计算合法合成 proof 重放同一 token 仍拒绝。数据库 consumed 数量严格增加 1；同批原有 MySQL、BNet/HTTPS 真实进程测试和退出清理通过。专项 2/2（47.63 秒），最终全量 19/19（61.58 秒）。未开放生产 RealmJoin、未启动真实客户端，未使用正式签名材料。
