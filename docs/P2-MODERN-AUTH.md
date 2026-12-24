# P2：现代登录、认证和 Realm 接入开发设计

## 目标与证据边界

目标本地客户端 `wowf`、zhCN、1.60.1.71619。不能将现代客户端视为 3.3.5a；旧 `src/server/apps/authserver/Server/AuthSession.cpp` 的 `AUTH_LOGON_CHALLENGE_C.build` 是 uint16，71619 无法表示。保留旧 authserver，现代认证新增独立协议层，不截断 build、不修改客户端、不绕过 TLS、签名、密码或会话校验，不使用官方服务账号或复制参考项目私钥。

用户给出的 [Karrz-playerbots-wow-forever](https://github.com/Karrz1/Karrz-playerbots-wow-forever) 的核心参考固定 [Karrz1/ForeverCore@719197e](https://github.com/Karrz1/ForeverCore/tree/719197e82751d95831b72f6cc01f2d2ee14f907c)，参考版本 71542，不等于本地 71619。只重用可验证的协议结构和适当许可实现，保留来源和版权。参考结构：`src/server/bnetserver/Server/Session.cpp`（TLS 后的大端 uint16 header length、protobuf `Header`、payload）；`Services/AuthenticationService.cpp`、`GameUtilitiesService.cpp`（认证与 Realm），`REST/LoginRESTService.cpp`（密码证明和票据），`src/server/shared/Realm/ClientBuildInfo.cpp`（uint32 build、平台变体），`src/server/proto/Client/rpc_types.pb.h`（Header wire fields），`src/server/proto/Login/Login.proto`。参考端使用旧 protobuf 2.6 生成代码，不能直接假定现代依赖可兼容或照搬私钥、版本密钥。

## 分阶段验收

| 阶段 | 交付 | 可验收条件 |
| --- | --- | --- |
| P2-A | 实际执行现有 authserver/worldserver 编译基线 | 可定位 MySQL SDK、配置成功、实际编译目标。已有 `C:/mysql` SDK 8.4.13，仅编译，勿读写其 data 目录或启动现有数据库服务。编译错误可复现、修复后重新验证。 |
| P2-B1 | BNet RPC 帧组件 | 以真实参考 wire 结构解析 uint16 BE header 长度、完整 Header 必需 fields service_id=1/token=3、size=5、method_id=2、status=6、fixed32 service_hash=11。分片、合包、空 payload、未知合法字段、超长和畸形输入等自动测试。没有完整 protobuf 服务、TLS 或客户端证据时保持关闭，不宣称实际登录。 |
| P2-B2 | 独立可选现代 BNet TLS transport、RPC 及 protobuf service schema | 使用标准 TLS 和独立开发配置/名称，不使用公开参考项目私钥；默认监听本地并明确配置，证书必须用合法信任机制；限制输入、连接与请求；建立 Connect 和版本验证最小交换，未验证 build 拒绝。 |
| P2-C | 本地账号、密码验证、短期一次性登录票据 | 详细设计数据库 schema 与迁移、使用经过审查的密码/SRP 实现、随机票据、哈希存储和过期/重放/撤销，测试失败路径。不纳入真实账户、密码或 session 日志。 |
| P2-D | Realm list 与 world session | 现代 uint32 build/product/locale 独立匹配，真实 game account 权限与 Realm 列表，不能复用 legacy 16 位 build 或绕过会话校验。worldserver 需 P3 的 framing/opcode/GUID 适配及安全会话验证。 |
| P2-E | 真实客户端本地测试 | 在用户控制的合法网络配置和测试账户内验证 TLS、登录、realm 列表、拒绝异常。仅证据通过后标记 P2 完成。 |

## P2-B1 实施约束

参考 `Session.cpp` 的 payload cap 为 0x100000；保留 uint16 header 长度边界、拒绝 0 长度 header、拒绝缺必需字段/截断/溢出、禁止任意分配。使用现有 C++20 std::span 为调用方已有网络缓冲区提供只读视图，明确 `Incomplete`、`Invalid`、`Complete`，输出完整 frame 消费字节数；不吞下一帧。Wire varint 至多 10 bytes、uint32 强制范围，fixed32 小端；未知按 wire 0/1/2/5 安全跳过，未知 group 和重复路由关键字段 fail closed。此组件只处理可验证的 envelope，不自行实现全量 protobuf 服务/消息语义，后续 B2 使用维护中的正式 protobuf 库与已验证的服务定义。组件置于 shared/Network，独立无 DB 测试目标编译同一份真实源码，固定 wire fixture 不使用真实账号及网络抓取。

## 编译策略

`build-forever-server` 与 P1 原生地图构建目录分离，CMake `APPS_BUILD=all`、`TOOLS_BUILD=none`、MySQL root 指向本机 SDK，先编译 authserver，再编译 worldserver，在资源允许时逐步验证。没有配置隔离测试数据库前不启动服务器、不访问现有 MySQL 数据。

P1 单 tile 地形/VMAP/MMAP 已原生验收，P1 全世界流水线和 DB2 接入继续保留开发任务，P2/P3 并行消除主阻塞。
