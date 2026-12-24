# P2-C：本地现代账号、SRP 密码证明和登录票据设计

## 证据与范围

固定参考 [ForeverCore@719197e SRP6.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/common/Cryptography/Authentication/SRP6.h)、[SRP6.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/common/Cryptography/Authentication/SRP6.cpp)、[LoginRESTService.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/bnetserver/REST/LoginRESTService.cpp)、[Login.proto](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/proto/Login/Login.proto)。现代 REST login challenge 默认参考 SRP v2 + SHA256 transcript（x 使用 PBKDF2-HMAC-SHA512 15000 iterations，2048-bit N/g=2），不仅是旧 Grunt SRP6/SHA1。客户端 target 尚未真实走过此流程；仅本地测试账号，不向官方服务发送请求，不使用真实第三方账号、官方服务器证书/私钥或跳过安全认证。

## C1：现代 SRP2 独立密码证明

1. 按 reference v2 结构基于现有 OpenSSL 和 BigNumber，保持 protocol N/g、hash、正有符号大端证据编码、signed PBKDF2 x 语义、A/B/u/S/M1/M2 精确的 wire；只支持 v2/SHA256 transcript，其他版本必须后续有证据才接入。用户名使用独立本地账号规范（ASCII 本地名、`@local`、明确规范化），参考 `srpUsername = hex(SHA256(normalizedLogin))`；密码不转换大小写、不存明文，服务端仅保存随机 32 byte salt、2048-bit verifier、算法版本。
2. 使用 OpenSSL CSPRNG 为每次 challenge 生成非零私有 b；私有指数 modular exponent 采用 constant-time OpenSSL primitive，严格校验 0<A<N、u 非零、verifier 范围、固定最大长度；M1 固定字节 constant-time compare，成功才返回 M2。每个 challenge 只能验证一次，失败/超时也销毁，绑定账号、TLS 会话、创建时间；秘密数据尽量清除，不记录密码、b、S、M1 或票据原文。协议 PBKDF2 轮数必须匹配客户端，不自改成不兼容算法；对真实账号使用长唯一密码、限制失败次数与时间窗。
3. 首先建立独立 Python 标准库 synthetic fixtures（固定临时 a/b/salt，仅测试，不作为生产 RNG），直接用 hashlib.pbkdf2_hmac、sha256、整数 pow 重算 v、A/B/u、共享 S、M1/M2；至少两例覆盖 PBKDF2 摘要高位正/负。原生 C++ 与 fixture 精确比对，错误口令、篡改 M1、零/负/越界 A、重复 challenge 均拒绝。不要为验证而添加可设置生产私有 b 的公共接口；固定向量仅测试内部算法。通过后再集成真正认证服务。

## C2：短期登录票据、账号关系和 REST

- 现代账号表/迁移独立于现有 `account` legacy salt/verifier，记录唯一 normalized local login、srp_version/salt/verifier、状态与创建时间；现代 game account link 指向现有本地角色账号，唯一链接，不改变已有账号或自动创建管理员。只提交 SQL 和隔离测试，不访问现有 MySQL data。迁移以实际现有 login DB schema 为准，编译/SQL 验证后用专用测试数据库验收。
- 票据 `TC-` + 40 hex（参考格式，20 bytes CSPRNG 随机），服务只存 SHA256 digest、account id、用途、创建/过期及 consumed/revoked 状态。短期有效、常量时间/原子验证；合法已证明的账号才能发。REST game-account 列表只读有效 web ticket；BNet VerifyWebCredentials 成功将票据原子转为已认证会话并标记消费，一次性、跨账号和重放拒绝，world 连接另有独立会话凭据；不复用 ticket 成为永久密码。后续通过事务/唯一约束验证并发消费，无明文或真实票据日志。
- 依据 reference `GET /bnetserver/login/`（form）、`POST /bnetserver/login/srp/`（challenge）、`POST /bnetserver/login/`（proof/result）及 `GET /bnetserver/gameAccounts/`（有效票据）实现最小契合的 HTTPS routes 和 JSON schema。只许明确的本地 HTTPS 信任，禁止参考 dev wildcard 的 HTTP 降级，未完成的 endpoints fail closed；未知账号与错误密码统一低信息响应，严格请求大小/类型、失败速率限制、挑战过期、会话取消。无证据暂不实现 launcher remember/refresh 或明文密码 fallback；正常拒绝而不是模拟成功。
- `ConnectService` 是纯 transport state，不能作为认证；现代 Logon v1/v2 都必须先通过 71619 uint32 identity gate（根据真实 wire 校准 program、platform、locale），再发合法 challenge，引导本地 REST；SRP proof 成功、票据验证、账号权限均通过后才标记现代 BNet authenticated，随后 Realm 权限和 P3 world session 验证。

## 逐项验收

C1：真实 reference 结构密码证明 synthetic fixtures + negative/replay tests；C2：真实本地 HTTPS 路由、隔离账号库、票据到期和并发消费测试；C3：现代 BNet Logon/VerifyWebCredentials 服务集成、目标 71619 真实客户端通过合法信任机制完成登录。任何一项未实测不能标记现代认证完毕，不能以开发测试账号绕过目标客户端检查。
