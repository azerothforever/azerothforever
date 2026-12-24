# P2-C2C — 现代本地 HTTPS 登录接口与真实回环交互

## 精确参考

固定 [ForeverCore `Login.proto`@719197e](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/proto/Login/Login.proto)、[LoginRESTService.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/bnetserver/REST/LoginRESTService.cpp)、[LoginHttpSession.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/bnetserver/REST/LoginHttpSession.cpp)、[ProtobufJSON.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/shared/JSON/ProtobufJSON.cpp)。参考 JSON 使用 proto 字段名和 enum 字符串。保留真实 wire 形状，**不**沿用不安全 HTTP 降级、不用官方证书/账号、不会以客户端信任修改绕过 TLS。目标 71619 实际客户端尚未完成测试。

## Router（先独立验收）

采用机器现有 Boost 1.81 Beast HTTP 与维护中的 Boost.JSON 库。`LocalLoginHttp` 接受经过 TLS adapter 的 request、真实对端地址、steady_clock 时间；显式配置 HTTPS origin（禁止从客户端 Host header 构造 URL），所有请求体最大 8192 bytes，受控 JSON 对象与字段长度、输入 ID 去重，不保存/记录凭据、票据或 cookie 原文。无 signal 发送未认证服务入口。

- `GET /bnetserver/login/`：`type: "LOGIN_FORM"`、`inputs` (`account_name` text、`password` password、`log_in_submit` submit，最大长度仅本地识别范围)，`srp_url: <明确的 https origin>/bnetserver/login/srp/`。
- `POST /bnetserver/login/srp/`：严格 JSON `LoginForm`（required platform_id/program_id/version，inputs 数组，单一 account_name）；这些 REST 字段有界，实际 build 检查在现代 BNet gate，不能用未知 launcher 版本代替。拒绝任何非空明文 password；通过 `LocalLoginService::Begin` 创建 SRP2 challenge，回应 `version:2`, `iterations:15000`, `modulus`, `generator`, `hash_function:"SHA-256"`, `username`, `salt`, `public_B`。cookie `JSESSIONID=<LC- token>; Path=/bnetserver; Secure; HttpOnly; SameSite=None`（host-only，不信任 Host）。合法未知账号返回同形 dummy challenge，不发票据。
- `POST /bnetserver/login/`：JSON inputs account_name / public_A / client_evidence_M1，严格 hex 长度及字符（A 最大 256 byte、M1 最大 32 byte，正数大端；可补前导零）、仅单个有效 JSESSIONID cookie，拒绝非空 password 和重复 input id。提交即消费入参归属挑战（含语法错误有 cookie 时 discard），经真实 SRP 校验与账号当前状态通过才返回 `authentication_state:"DONE"`、login_ticket、server_evidence_M2。错误 proof/超时/账户不匹配/重放等统一 `DONE` 无 ticket；格式错误 400 `LOGIN/UNABLE_TO_DECODE`。清除消费的 cookie。绝不走 plaintext/password fallback。
- `GET /bnetserver/gameAccounts/`：标准 Basic authorization Base64（解码 `TC-<40 hex>` 或 `TC-<40 hex>:`），有效本地 ticket 只读 Lookup，调用授权账号映射 callback 返回 `game_accounts` 列表（display_name、expansion、is_suspended/banned）；无效/过期/已消费/禁用 401。不开默认 game account，调用方需确保关联本地授权记录。未知路径/方法 404/405，其他接口留待证据后开放。
- IP/account 固定窗口节流：以 TLS socket 的真实地址为 key，不信任转发头；每来源默认 60 request/60sec、每规范化登录默认 10 POST/60sec，map 容量 1024，过期清除、满则拒绝，429 无明文错误细节。路由内捕获解码异常统一失败、不记录用户内容。回应 no-store、JSON content type。rate limit 仅进程内，生产多进程数据库持久化/更严格风控仍待验收。

## TLS HTTP session

添加单连接 `LoginHttpsConnection`，Boost.Beast SSL stream，调用者需要已合法配置的 TLS context，复用 `ConfigureServerTls`。不自动开监听、只做 TCP 连接传输。真实 loopback tests 用单独 localhost 自签名测试证书和显式客户端信任，verify_peer/hostname，**不改系统信任或游戏客户端**。async handshake/read/write、每步限时（现有 TLS 1.2+ 配置）、header/body 8192 bytes 限制、有界 buffer、keep-alive；错误或超时关闭，禁止请求绕过 body limit。使用 strand 或单线程 executor 顺序处理连接，路由状态自身 mutex 安全。

验收：独立 router 严格 JSON shape、cookie、SRP proof 与票据授权、失败和节流；真实本地 TLS HTTP 完整 GET form → SRP challenge → 独立客户端随机 proof → M2/ticket → Basic account list → ticket 消费后拒绝；错误 proof/重放、无 TLS 或错误证书、非法/超大请求拒绝。实际游戏客户端、真实数据库/realm 仍需之后验收。本阶段只有 loopback 合成账号。
