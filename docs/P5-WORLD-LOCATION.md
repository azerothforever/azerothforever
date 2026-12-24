# P5-B1 角色进入世界前的持久化候选位置读取

## 范围

P4 的独立现代 roster 已按认证 WorldIdentity 查询；P5-A1 能独立编码 24-byte 初始化及移动候选报文，但 roster 的 Position 是列表 slot，不是世界位置，不得将其当作 map 或 XYZO。新增只读角色选择及保存位置查询，仍只在合成测试中使用，不建立生产进入世界入口，不发成功报文，不授予移动权限。

## 设计与数据库迁移

- 只在 pending_db_characters 添加幂等 CREATE TABLE IF NOT EXISTS 新表 forever_character_location。主键 realm_address/guid（与 roster 一致），显式 bnet_account_id、game_account_id、game_region、client_build=71619；map_id 为非负 i32 范围，x/y/z/orientation 为 FLOAT NOT NULL，revision 为正 u64。保留独立 owner 防止过期转移后误关联，不删除或迁移任何 legacy 数据。不预置位置、不自动填缺失 race/class。
- 只读 repository 采用准备语句，以 roster 的 Bnet/game/realm/region + 16-byte 非空 GUID 精确筛选，JOIN location 同一 realm、GUID 和 Bnet/game/region owner，LIMIT 2；读取全部明确必要字段，包括 build/revision/map/四坐标；任何数据库错误抛出，缺行返回明确 unavailable，不从其他角色、旧 realm、slot 或客户端 payload 获取位置。要求 schema 验证；保持原 roster List API，不更改 auth schema。
- 使用现有共享 DB helper（准备语句、线程/连接所有权、SELECT-only 测试账户）；FLOAT 类型明确绑定 MYSQL_TYPE_FLOAT。拒绝无效 identity、GUID 非规范、build 不一致、revision=0、map 负数/溢出、非有限坐标，重复行或截断一律失败。只读返回持久化候选值，不代表地图已加载、位置可达或碰撞安全。
- 认证由 P3/P4 ACK 后的 WorldIdentity 负责，选择对象仍须 exact scope；位置查询应在 bounded worker，由现有连接处理但此阶段只做隔离仓库/纯函数测试，不注册实际 opcode、不使用真实账号或客户端信任材料。

## 验证及风险

真实临时 AFModernTest_ MySQL (shared memory, --no-defaults --skip-networking)，仅 characters 合成库与 SELECT-only 账户，授权 scope/guid 命中，错 bnet/game/realm/region/guid、缺 location、错 owner、旧 build、无效 revision、负 map、非法位置拒绝；用户本机常规 C:\mysql\data 不访问。准备 SQL/DDL 只在临时库应用，测试账户不能写。两账户同 realm、跨 realm GUID 验证，真实传回明确 24-byte 候选初始化值仅作为独立测试向量，不开启正式登录。全协议回归与 SQL/C++ style。

后续 P5-B2 另行设计位置/地图/角色状态授权及场景初始化（地图库存仅为局部证据），必须验证 world identity 和 selected GUID exact match、存在且可用的地形、碰撞和加载状态；不根据客户端位置直接写库。任何正式信任缺失仍保持拒绝。

## P5-B1 实测

Win64 Release 编译受影响 MySQL repository、World connection、bnetserver 成功；全协议 CTest 24/24（52.85 秒），隔离 MySQL 专项 33.22 秒，临时 shared-memory 服务正常停止。两次幂等迁移无初始行，4 条位置 fixture 精确验证 Bnet/game/realm/region/GUID，拒绝缺失、stale owner、跨账户、无效 GUID、错误 build，两个 realm 的相同 GUID 获得各自独立位置，正确角色的持续读取 revision 不变；负 map、旧 build、零 revision、NULL 由 DDL 拒绝。仅两个 SELECT 权限，24-byte candidate initialization 与此前独立向量一致。C++ 及新增 pending SQL scoped codestyle 均通过；未操作用户现有数据库、未进入正式 World handler。
