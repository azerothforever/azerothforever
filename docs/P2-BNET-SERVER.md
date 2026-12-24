# P2-F：现代 bnetserver 独立服务入口与集成验收

## 目标与依赖

在 legacy authserver/worldserver 保持原状的前提下，提供可明确配置、仅本地回环绑定的现代 BNet v2 + HTTPS 登录服务。依赖 P2-B2 Connect/认证 v2 真实 TLS 验证、P2-C2E 数据库 repository、P2-C2C HTTPS router。不要把尚未通过官方 Protobuf 运行时编译的 BNet 逻辑宣称为可运行服务。先完成独立集成测试，再考虑 root CMake 的 opt-in target 和安装。P2-F 仅代表登录服务，不包括真实 Realm join、World auth 或完整 71619 客户端支持。

## 1. 启动、配置与 TLS

- 单一可执行入口 `bnetserver`；默认不开启对外监听或自动启动数据库。可独立执行 `--version` / `--help`（不读密钥、不连接数据库），配置参数显式提供；Windows/Linux 以同一 C++20/CMake 框架构建，复用 Boost.Asio/Beast、OpenSSL、官方现代 Protobuf SDK、MySQL C API。
- 明确 `--bnet-port`、`--https-port`，本阶段固定 127.0.0.1，拒绝同一端口与非法地址/端口。测试允许 OS 分配端口 0，但生产配置不得使用 0。HTTPS origin 必须是合法 https URI（显式端口与 listener 一致，无用户凭据、路径/查询/片段）；认证通知 login URL 由同一个 origin + `/bnetserver/login/` 构造（以已验证 router route 为准，不新增重定向）。
- 要求服务证书链、匹配私钥和客户端正常信任；TLS 1.2+；不内置测试证书与 key，不默认 insecure、不关闭 hostname/证书验证、不生成或安装客户端信任根。只有独立集成 fixture 使用临时自签测试证书与明确测试 CA。正式客户端必须走用户授权的合法 server trust，缺少即 fail closed。
- MySQL 明确 Host/Port/User/Database/CA，TCP VERIFY_IDENTITY；Windows isolated test 可显式 shared-memory，不能 TCP fallback。密码从专门环境变量或访问受限文件读取，不从命令行、日志、仓库、配置示例泄漏。使用权限最小账号，迁移先由单独步骤审核执行；服务不建库、不调整用户权限、不自动清理/迁移旧账号。
- 启动顺序：解析/验证配置 → TLS 上下文 → MySQL library → repository → 双端口 bind/listen → 开始 accept。任一失败不进入 accept，返回非零，无半启动。先验证账户 schema 是否可用；不能使用假账号或虚构 realm。日志仅服务状态、脱敏错误代码，不能输出密码、票据、SRP 证明、session key、原始请求、异常中敏感连接串。

## 2. 生命周期与认证连接

- 全局持有 `ModernMysqlLibrary`、`shared_ptr<ModernAuthRepository>`、LocalLoginService，使用同一真实 repository 做 account lookup/active/game mapping/persistent ticket backend；HTTP router 和每条 BNet session 回调显式映射 repository 的游戏账号信息，不增补不存在的账号。
- 复用 `BnetRpcConnection` 与 `LoginHttpsConnection`；每条 BNet socket 独有 `ModernBnetSession`，共享 LocalLoginService；server transport id 与 per-connection session id 由进程启动 epoch 和严格单调/安全随机非零 label 分配，碰撞拒绝，不能成为授权凭据。Handle 每次使用真实 steady_clock（票据 DB 时间以 UTC 为准）、system clock 毫秒（wire 时间）。通知/应答和账号授权以已验证 v2 握手为准。
- 监听器采用异步 accept，分别设置全局连接上限、pending dispatch 上限，IO worker 管理 TLS（握手/读写和超时），DB/SRP callback 由独立固定数量工作线程运行，禁止同步 DB 调用阻塞 IO 或 legacy world 线程。不要一个连接创建无限线程；当前同步 dispatcher 需增加可选异步 dispatch adapter，只有请求解析完成后 post 给有界队列，保留输入所有权，完成后回原连接 strand，检查 generation/closed 状态；当队列满或超时，关闭连接，不执行重复/陈旧认证。每条连接最多一个 in-flight request。保留现有同步测试路径以防行为回归，不在 handler 内同时读写 socket。
- 停机通过 signal/console event 关闭 acceptors、停止新 dispatch，连接取消/超时，清空/等待受控 DB worker，随后 join IO/worker，再析构 router/login、repository、MySQL library。数据库断线、证书错误、过载时拒绝认证，不自动以相同 token 重试。测试覆盖服务停止、两端口释放和连接回调不访问已析构对象。

## 3. 验收顺序

1. **P2-F1**：独立 target 编译，命令参数验证、缺证书/错 CA/库不可用/端口碰撞失败且无监听；正常测试 TLS listener 启停，两套 socket 都是 loopback，负载上限与超时可观测。
2. **P2-F2**：独立 MySQL 8.4.13 shared-memory 迁移和 synthetic account fixture 启动真实 bnetserver 子进程，从真实 TCP TLS BNet Connect → 71619 Logon → HTTPS form/挑战/独立 SRP2 proof → 持久化票据与 game accounts → VerifyAuthToken → LogonComplete，拒绝失败/重复/过期/禁用/锁定账号、伪造票据和证书。重复连接或独立 BNet 连接竞争同票据，只有一个成功；利用拒绝队列和故意慢连接验证未占满 IO。测试完明确终止本子进程和隔离数据库，不触及现有 C:\mysql\data。
3. **P2-F3**：全部协议回归、native Release、`--version`；记录实际日志、Git commit 与 push；README 只记录已实测构建和本地配置，不承诺真实客户端登录。随后才衔接 P2-D/P3 Realm 与 World（参考 docs/P3-WORLD-PROTOCOL.md），真客户端验收单列。

当前状态：设计完成；依赖官方 Protobuf SDK 编译及真实 BNet v2 测试，尚未实现服务入口。

## P2-F1a 实测（2026-12-24）

实现有界 Boost.Asio worker pool（同时统计 running+queued，满载拒绝、停止接收、排空），BNet/HTTPS TLS transport 可选异步 dispatcher。仅一项 in-flight 请求，保持输入所有权直至工作完成，回 strand 才处理应答；排队超时取消、关闭后不再执行尚未开始的任务，已开始任务的结果不回传。原同步路径保留。纯配置解析拒绝端口冲突、0/越界、非回环或错误 HTTPS origin、未知/重复/缺失参数、TCP 无 CA、混合 shared-memory/TCP，密码不接收命令行参数，help/version 不访问资源。完成异步实际登录改造后全量 15/15（36.70 秒），追加配置和双 TLS 饱和、排队超时、取消后不进入 handler 的专项 3/3（1.38 秒）。独立服务主程序尚待编译与隔离进程验收。


## P2-F1b/F2 验证（2026-12-24）

- `FOREVER_BNET_SERVER=ON` 生成独立 Win64 Release `bnetserver.exe`。实际 --help/--version 退出 0；非法端口、缺失证书退出 1。监听固定 127.0.0.1，禁止地址复用，TLS 1.2+，加载证书链并检查有效期、HTTPS origin hostname 与匹配私钥。服务启动时 prepare-only 校验数据库 schema/读写权限，失败不监听；不自动运行 migration 或启动数据库。
- 在唯一临时 MySQL 8.4.13 shared-memory/skip-networking 实例使用随机临时密码（环境变量），服务账户仅 SELECT legacy account/account_banned 和现代账号/映射/票据，INSERT/UPDATE/DELETE 仅票据表（DELETE 用于已有的过期票据清理）。首次真实验证发现清理权限缺失，已加最小范围权限与 prepare 探针复测成功。
- 新 bnetserver **独立子进程** 两条真实 TLS 回环，独立客户端 Connect → 精确 71619 Logon → HTTPS 动态 SRP2 证明 → 持久化 ticket → VerifyAuthToken → LogonComplete，实际 MySQL 已消费票据恰好 +1；重放与未授权/禁用游戏账号拒绝。错误 DB 凭据、缺 schema、证书名称错、第二端口冲突无半启动；Windows CTRL_BREAK 专属进程组优雅退出0，两端口已释放，测试数据库单独关闭，未触碰 C:/mysql/data。
- 完整 CTest 16/16 43.84 秒，最终关闭地址复用后隔离 MySQL/独立服务器专项 1/1 27.86 秒。真实正式 WoW 客户端仍未登录；P2-D Realm 与 P3 World 验收独立。

### 本地构建与安全配置（开发）

已安装官方 Protobuf 33.4/Abseil SDK、Boost、OpenSSL、MySQL 8 SDK 后，从仓库根目录执行：

```powershell
cmake -S tools/forever-protocol -B build-forever-protocol -DFOREVER_BNET_CONNECT_TESTS=ON -DFOREVER_BNET_SERVER=ON "-DCMAKE_PREFIX_PATH=<protobuf-sdk>" "-DFOREVER_MYSQL_ROOT=<mysql-sdk>"
cmake --build build-forever-protocol --config Release --target bnetserver
.\build-forever-protocol\modern-auth\Release\bnetserver.exe --help
```

正常启动需预先显式迁移/最小权限授权的独立数据库、用户合法提供的证书链和匹配私钥、HTTPS localhost（或 127.0.0.1）origin 对应合法证书、两个不冲突回环端口、数据库安全 CA 及环境变量 `FOREVER_BNET_DB_PASSWORD`（不把密码写命令行或仓库）。仅测试模式用明确隔离的 shared-memory 实例；不更改正式客户端、CA 信任及任何现有数据库服务。不提供默认账号、密码、真实 online realm 或客户端补丁。

P2-D2b 更新：独立 bnetserver 启动还要求事先应用 `2026_12_24_01.sql`（独立 modern Realm metadata 表、默认空）；服务账户该表只需 SELECT。启动仅加载一次目录，配置更新后显式重启，未验证 World 的 realm 全为 offline。隔离 MySQL 两次真实进程（空/显式离线目录）验证通过，详见 [P2 Realm 数据文档](P2-REALM-DATA.md)。
