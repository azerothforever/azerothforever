# P2-C2A — 本地 modern 登录状态与短期票据

## 安全边界与目的

在 P2-C1 已实测 SRP2 基础上先完成**进程内**登录状态与票据契约，便于单元测试和之后的 TLS REST / BNet 集成。运行时生产账号存储、跨 bnet/world 进程共享票据最终必须使用明确的独立数据库事务，不以进程内模拟掩盖跨进程需求。禁止写入已有 MySQL data 或暴露未具备认证/限流的公网服务。只使用合成账号验证，不能拿公开或他人的 Battle.net 账号作为本地凭据。

## LoginTicketStore

- 从已通过 SRP2 的本地 account id 发行 `TC-` + 40 uppercase hex（参考 `ForeverCore@719197e LoginRESTService.cpp` 格式），20 bytes OpenSSL CSPRNG。仅保留 SHA256 digest → account id、steady_clock 过期时间；默认 5min，正 TTL 上限 1h，默认容量 1024。到期对象及时清理；容量满拒绝新发行而不是无声撤销有效凭据。无明文存储、日志、固定 seed。
- `Lookup` 仅给已掌握有效 ticket 的本地账号列表只读用途，不消费；`Consume` 在同一 mutex 下检查未到期并擦除，防止并发双重消费。`Revoke` 显式使 ticket 无效。错误长度/前缀/编码、篡改/过期/已消费/撤销均返回统一未授权。ticket 非密码、不能自动视为 world session；实际服务从 ID 再核对账号状态、授权及 realm。数据库版则对应唯一 digest 与原子 conditional consume，服务重启时内存票据自然失效。
- 独立 CTest 覆盖格式、随机发行、绑定账号、篡改、精确到期边界、容量、撤销、只读查询不消费、并发同一 ticket 恰好一次成功。测试不连接真实数据库。

## LocalLoginService 与后续 TLS REST

- 明确本地命名：ASCII 用户名 1-64 字节，仅 `[A-Za-z0-9._-]`，可尾随 `@local`，归一为 uppercase `NAME@LOCAL`，不认其他真实邮箱域。使用独立账号查询 callback 读取 account id、当前启用状态、SRP2 salt/verifier；开发测试以合成记录替代未来 DB adapter。验证返回记录与查询身份匹配。
- Begin 生成高熵 cookie/session id（单独类型，digest 持有 state），SRP2 challenge 绑定本地账号、归一登录、salt/verifier snapshot，短期（默认 60sec）、有界、并发安全。对身份不存在/禁用的规范格式请求创建同形 dummy SRP challenge（随机 dummy verifier 及每身份 HMAC 假 salt，永不有资格发 ticket）。未知或禁用账户不返回可区分密码正确的成功状态。方能拒绝用户枚举；未来数据库和 HTTP 需进一步做统一失败路径、节流。
- Complete 在 mutex 下先取出并销毁挑战，确认未过期及同一归一 login，解锁后实际 SRP proof verify；只有证明通过、账号仍启用、账号 id 与 verifier/salt 未变化，才发行本地 ticket 与 M2。格式错误、错误账号、过期、重放、修改 proof 均不发票。禁止默认账户及跳过 SRP。
- REST Https：参照 reference `GET /bnetserver/login/` form、`POST /bnetserver/login/srp/` challenge、`POST /bnetserver/login/` proof、`GET /bnetserver/gameAccounts/`。明确请求体/字段大小、cookie、方法和路径；JSON 序列化使用已维护库，TLS 仅合法本地配置，未知服务 RPC 拒绝。测试先证明 in-process 随机 challenge 与客户端独立计算 M1→M2→ticket，再用真实 loopback TLS 走完整本地 HTTP 请求、拒绝错误 credential/replay/过期。真实 71619 仍需后续真实客户端验收。
