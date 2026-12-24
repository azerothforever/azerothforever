# P2-C2E — MySQL 现代认证仓储适配与持久化票据

## 选型与边界

基于已实测的 `forever_bnet_account` / `forever_bnet_game_account` / `forever_bnet_login_ticket` schema。现有 core `LoginDatabase`/`ModuleDatabasePool` 已支持 prepared query、事务与更新，但公开写操作未提供同连接 affected rows 检查；不能以普通 Execute 返回或独立连接 SELECT 认定原子消费。为现代 auth 的独立服务入口，将实际 MySQL C SDK 8.4 做一个小型专用同步 repository（单连接受 mutex 保护、prepared statements、连接/读写超时），不改变既有 legacy LoginDatabase/workerpool。网关仍限制每来源/账号并发，实际生产需将同步 DB 查询放在独立受限 worker，不阻塞共享 world 线程。不要改变 MySQL 系统服务。

连接选项明确：Windows isolated test 使用 `MYSQL_PROTOCOL_MEMORY` + 唯一 shared-memory 名称、服务端 require_secure_transport；正常 TCP 必须 `SSL_MODE_VERIFY_IDENTITY` 与用户提供合法 CA，拒绝无 CA/不安全 transport。密码仅来自调用者显式配置/环境，禁止写到日志、Git、命令行，测试由隔离脚本向子进程传临时 synthetic 凭据。使用 `mysql_library_init` / 结束与线程上下文，所有失败 fail closed，不自动重连/重试事务造成重复验证。

## Adapter

- `LocalLoginService` 接受可选 `LoginTicketBackend`，默认仍为已验证的 `LoginTicketStore` 内存实现，用于单元测试。生产 `ModernAuthRepository` 实现同一接口，从数据库服务器 UTC 得到发行/期限、用随机 token 与 digest，事务消费时控制同一连接。
- Prepared `AccountByLogin(login)` 查询现代身份 exact id/login/salt/verifier/version/enabled，验证固定字节宽度、UTF8 不混淆 ASCII，驳回不支持版本或记录。`AccountEnabled(id)` 真实查询，LocalLoginService 继续重验账户当前资格。现代 game mapping 查询 join 旧 account、账户启用与明确关联、有效 `account_banned` 拒绝、旧 `locked`/非默认 lock_country 在实际 IP/国家校验未接入时 fail closed；返回真实 id/display_name/region/expansion，不自动授权游戏账号。
- `IssueForVerifiedAccount`: digest PK、INSERT..SELECT enabled account、UTC 时间、有限 5min、容量过期清理有界；affected rows=1 才交回 ticket。Lookup 只读未过期/未消费/未撤销启用账号。Consume `START TRANSACTION` 后一个 conditional UPDATE JOIN，必须 mysql_stmt_affected_rows ==1；同连接读回 account id、`COMMIT` 成功才返回，异常 rollback、失败不认证。Revoke 显式记录时间。账号 disabled/未知均 fail closed。
- C++ 测试目标在现有 isolated MySQL verifier 脚本中以 unique shared-memory 名、测试 DB 及进程临时 secret 启动，验证真实 C API prepared reads、动态随机 SRP2 proof → persisted ticket、真实两独立 repository 连接并发消费一次，ticket 绑定和授权局限。旧表、用户真实 MySQL data 不读不写；测试关闭 isolated server。暂不开放生产 listener 或真实数据库登录。

后续以实际 BNet/HTTPS server app 组合 repository + LocalLoginService + v2 Session，使用显式 TLS certificate/CA 和实际 game accounts，剩余 Realm/world 适配与真实客户端测试独立推进。

## 2026-12-24 Windows 验证

- 实际 MySQL 8.4.13 独立共享内存实例，C++ prepared repository 与持久化票据测试通过；独立运行 1/1（24.40 秒），完整协议回归 9/9（31.97 秒）。
- 动态 SRP2 凭据、授权游戏账号过滤、两条独立数据库连接竞争的一次性票据消费均通过；未触及现有 MySQL 数据。
- 当前已验证数据库适配器，尚未集成实际服务入口，也未验证正式客户端登录。
