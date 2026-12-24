# P2-C2D — modern 本地账号/授权映射与数据库一次性票据迁移

## 现有数据库证据与边界

本项目 `data/sql/base/db_auth/account.sql` 使用 `account.id INT UNSIGNED`、InnoDB、旧 SRP salt/verifier 均 BINARY(32)。现有 `updates_include.sql` 已包含 `$/data/sql/updates/db_auth` (RELEASED)，当前最新更新 `2026_11_29_00.sql`。不改变该表或旧账号、密码证明、管理员权限、现有服务器配置。不读写或启动用户现有 `C:/mysql/data`。本阶段只提交 additive migration 和独立 MySQL SDK 同版本的测试（唯一 ignored test data dir，--no-defaults 明确 basedir/datadir，--skip-networking + 唯一本地 shared-memory name，不注册系统服务，不对外监听；测试账号/密码均合成，测试完成 shutdown）。

## Schema（独立表、无现有数据变更）

1. `forever_bnet_account`: BIGINT UNSIGNED id, ASCII binary unique `NAME@LOCAL` (max 70)，固定 modern SRP2 `srp_version=2`，32-byte salt、256-byte fixed BE verifier，enabled，显式 UTC DATETIME(6) 创建时间。DB 基础 CHECK（长宽、uppercase 本地域、version、enable），应用 NormalizeLocalLogin 仍严格 `[A-Za-z0-9._-]`；无明文密码、没有默认行。
2. `forever_bnet_game_account`: BIGINT local account FK + 原 `account.id` INT UNSIGNED FK（均 InnoDB），已有游戏账号仅可绑定一 modern 身份 (PK game_account_id)，每身份 display_name 唯一，显式非零 region，无自动绑定或默认管理员；删除账号联动清理其映射。将来列表 query 要核对现代账号启用、旧账号实际 ban/lock 等状态和映射，不因 local SRP2 就放行任何游戏账号。
3. `forever_bnet_login_ticket`: SHA256 BINARY(32) digest PK，不存 TC- 原文，account id FK、UTC issued_at/expires_at/consumed_at/revoked_at 时间与 expiry index、正有效期<=1h 约束、禁止消费发生在发行之前或截止之后。持久化供 DB adapter 与未来跨进程 BNet/HTTPS 共享。现有内存 LoginTicketStore 保留独立测试，未自动替换生产数据库。无永久密码、无正式凭据或 session key 入库。

## 一次性事务契约

- 实际已验证账号才能发行随机 `TC-` ticket（原文仅回给已认证客户端），存 digest。账号状态再次检查；lookup 仅对未消费/未撤销/未过期且 enabled 状态返回授权 id，用于游戏账号列表。
- 消费使用单 `UPDATE forever_bnet_login_ticket t JOIN forever_bnet_account a ON a.id=t.account_id SET t.consumed_at=UTC_TIMESTAMP(6) WHERE t.digest=? AND t.consumed_at IS NULL AND t.revoked_at IS NULL AND t.expires_at>UTC_TIMESTAMP(6) AND a.enabled=1`，同事务内必须确认 affected rows **恰好1** 才能查询绑定 id 并 commit；否则 rollback 与统一拒绝。InnoDB 行锁保证两个并发消费至多一个成功。撤销/过期/禁用拒绝，不伪造 auth success。数据库中的消费时间及发行/过期使用服务端 UTC，不能由客户端时间决定。
- 后续集成账号 query adapter（prepared statement，查询二进制 salt/verifier、disabled、账号映射与 legacy account_banned 状态）到 LocalLoginService；票据持久化 adapter 需要真正检查事务 affected row count，不能用事务返回但未看行数的写队列来认定消费成功。BNet v2 LogonComplete 后建立内存会话，后续 world handshake 独立安全校验。

## 迁移与实际验证

新增 `data/sql/updates/db_auth/2026_12_24_00.sql`，仅三张 `CREATE TABLE IF NOT EXISTS`，不修改既有 `account`/RBAC，不写默认用户。实际 isolated MySQL 8.4.13 使用真实 base `account.sql` 后 source migration 两次，验证三表/外键/约束、独立合成账号、唯一映射/重复拒绝、账号禁用/撤销/过期拒绝、并发两个实际独立连接消费行数之和=1、外键清理，旧表列数/记录不被迁移破坏。只在项目 ignored `build-forever-auth-dbtest/...` 启动独立测试进程；测试完成主动关闭。不写真实用户数据。此验收证明 DB schema 与 SQL 事务契约，不表示已从 C++ 接入实际账号库、更不证明真实 71619 客户端可登录。

### 实际隔离验证 transport 纠正
首次 named-pipe 测试已隔离关闭，现代 `caching_sha2_password` 拒绝不安全连接（ERROR 2061），对应 [MySQL 8.4 官方 secure transport 说明](https://dev.mysql.com/doc/refman/8.4/en/caching-sha2-pluggable-authentication.html)。改用 Windows `--shared-memory=ON --protocol=MEMORY`，唯一 shared-memory 名称，`--skip-networking --require_secure_transport=ON`；保留安全认证而不是降级插件或禁用校验。

### 实际 DDL 纠正
MySQL 8.4 `BINARY` 长度上限 255，独立执行收到 ERROR 1074。因此 256-byte verifier 改为 `VARBINARY(256) NOT NULL` + `CHECK OCTET_LENGTH(srp_verifier)=256`，确保精确大端长度且不隐式填充短 verifier。该修复来自真实数据库验证。
