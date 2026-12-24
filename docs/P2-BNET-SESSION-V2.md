# P2-B2C / C3 — BNet v2 认证会话与通知

## 参考及证据限制

公开固定参考 `Karrz1/ForeverCore@719197e`：`src/server/bnetserver/Services/AuthenticationService.cpp` V2、`src/server/bnetserver/Server/Session.cpp` SendRequest/SendResponse、`src/server/proto/Client/api/client/v2/{authentication_service,authentication_listener,authentication_types}.pb.h/.cc`、`src/server/proto/Client/api/common/v2/game_account_handle.pb.h`、`src/common/Utilities/FourCC.h`、`src/server/proto/BattlenetRpcErrorCodes.h`。采用官方 maintained protobuf 33.4（固定本地 SDK 正编译）做真实 schema，不手写 protobuf payload 或使用旧参考二进制。该参考 build 71542，目标 71619 实际 wire/客户端信任仍须独立验证。本地账号、真实 SRP2 与 HTTPS ticket 验收先完成。不能声称仅日志成功或单元测试=真实客户端登录。

## RPC transport 扩展

reference 认证请求可能在一次处理内发送 listener notification 加 request response 两帧；现有 `BnetRpcConnection` 一次只允许单帧输出。改变 handler 返回 `optional<Bytes>`：`nullopt` 明确关闭，engaged empty 明确表示已合法处理、无输出（例如被识别的 notification ACK），nonempty 必须是 1～2 个完整有效 RPC envelope，用 production DecodeRpcFrame 逐帧校验、所有帧完全消费，整批最多 2 × (2 + 65535 + 1 MiB)。任一无效/尾随/第三帧均整批关闭且不先发送任何部分。strand 不变、读写超时固定、拒绝无界输出、不伪造成功。擦除处理过的入站和已写出的敏感 buffer，未完成异步操作则析构时清理；保持原 TLS 信任和输入限制。独立回环验证双帧、合法无回复 ACK 后下一请求、无效整批拒绝与原有分片/边界/超时/证书失败。

## Auth v2 wire（按参考 fields/types）

- service original hash `0xC02F8216`，Logon method 1、VerifyAuthToken method 2、GenerateAuthToken method 3（未接入 refresh 前返回 ERROR_RPC_NOT_IMPLEMENTED `0xBC7`，不生成伪 ticket）。method 序号按参考低 30bit；必需 envelope service_id=0、hash、method、token；status response service_id FE，ciid 由 Connect 已建立。未知 service/无效通知 ACK fail closed。
- `LogonRequest`: optional uint32 title_id 1，string platform 2，string locale 3，uint32 application_version 4，LogonOptions 10（bytes auth_token 1 / user_agent string 2 / device_id string 3 等）。本地要求四字段存在且严格 71619、FourCC WoW=`0x00576F57`（参考字节左移、非安装 product wowf）、Wn64、zhCN，使用前述 uint32 target gate；拒绝错误 program/locale/platform/version，error 分别 0x4D/0x4E/0x4F/0x1C。
- `VerifyAuthTokenRequest` optional bytes auth_token 1，长度/格式交给 LocalLoginService::ConsumeTicket，所有失败返回 ERROR_DENIED 3、不能产生 auth state。未通过 Connect+Logon identity gate 即拒绝。有效本地已证明一用 ticket 才认证，cached token 未证明或已过期时退回 ExternalChallenge 而非放行。限定每连接尝试数、登录等待时间。
- listener original hash `0x9DA8116B`：OnExternalChallenge method4 `ExternalChallengeNotification` optional request_token string1, payload_type string2=`web_auth_url`, payload bytes3=`<配置 HTTPS origin>/bnetserver/login/`，通知后 status ACK token 与请求一致。server notification token 独立递增，有限记录可识别 ACK，未知 ACK 拒绝/关闭，发送多个帧仍由已有 TLS transport 严格检查。
- OnLogonComplete method1 `LogonCompleteNotification` optional uint32 error_code1、LogonRecord record2。LogonRecord optional uint64 account_id1, repeated GameAccountHandle2 (optional uint64 id1,uint32 title_id2,region3)，string battle_tag3/geoip_country4 (仅真实合法本地数据，可不填)、bytes session_key5(64 bytes CSPRNG)，其他 optional 未需字段不填。game account 由受授权 local account mapping callback 提供，禁止默认管理员、伪造 game account；已验证 web ticket 原子消费且账号仍有效才生成认证结果。随机 session key 内存敏感，不记录/入库；真正 world flow 继续 P3。session 状态只在成功构造完整回复后设置已认证，重复 Verify 不重新发凭据。

## 集成步骤及验收

先运行真实 protobuf Connect/KeepAlive 测试，TLS Connect 回环；再创建 per-TLS-connection ModernBnetSession（ConnectService + v2 Auth，独立会话，显式 HTTPS origin 和实际 LocalLoginService 同进程）。维持已验证 LocalLoginHttp + LoginHttpsConnection 和 shared LocalLoginService 的合成账号回环：protoc 生成 v2 schema，从客户端发送序列化 Logon，接收 ExternalChallenge、使用 HTTPS 真随机 SRP proof 获得短期 ticket，再发送 VerifyAuthToken，验证实际 protobuf LogonComplete 账号 id、game account ids、session key长度和 request/server token，验证 wrong build/程序/平台、未连接、未 Logon、无效 ticket/重放、无权限账户、过期，禁止不合法来源或客户端信任绕过。后续数据库 adapter 和 realm list 必须独立真实验收，此阶段无真实用户数据库。

## Windows 实测（2026-12-24）

官方 Protobuf 33.4 SDK 安装成功，生成 v2 schema、编译 Win64 Release static session 与真实 TLS + HTTPS 测试程序。独立动态 SRP2 客户端使用合成账号，验证 Connect → 精确 71619 build Logon → ExternalChallenge → HTTPS form/挑战/证明 → 一次性票据 → VerifyAuthToken → LogonComplete/真实授权映射回调。测试覆盖错误 build/program/platform/locale、未 Connect、无效或重放票据、拒绝越权。真实 TLS loopback 专项通过（0.24 秒）；完整 CTest 14/14（39.61 秒），包含独立 MySQL repository。尚未把 repository 接入真实双监听器服务进程，不能视为正式客户端已登录；下一步 P2-F。
