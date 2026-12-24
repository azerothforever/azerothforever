# P4-B3 账号范围只读现代角色列表存储（2026-12-24）

## 目标与边界

使用 ACK 完成后 GCM handler 获得的 WorldIdentity 作为唯一账号/Realm 范围。这里先完成角色列表元数据的安全持久化读取和真实隔离 MySQL 验收；不生成玩家 GUID、不创建角色、不触碰现有 characters 表，不开启生产监听/正式客户端 trust。3.3.5a 角色不可自动转换为现代角色。客户端列表请求仍是空 payload，任何指定账户的 payload 都拒绝；暂时不编码成功 71619 列表（参考格式未经目标客户端验证）。

## 存储和读取设计

- 在 characters 库添加独立、无初始数据的 forever_character_roster 表（pending_db_characters additive、IF NOT EXISTS，InnoDB）。不修改旧角色或 auth 库；按 realm_address、BnetAccount、GameAccount、GameRegion 显式范围，保留 build/platform/arch/client variant 的身份合法性检查，不用客户端原始 ID；GUID 用 BINARY(16) 与 ModernGuid 低位先顺序，所有零及缺最高类型字节拒绝；名称使用 VARBINARY(63) 保存 UTF8 字节，拒绝空、NUL、非法 UTF8（不等于合法创建名/敏感词）；race/class/sex/level 简单物理域检查。唯一 (realm_address,guid)，owner 索引，稳定 position, guid 排序。无自动生成或迁移旧行。
- 独立 ModernCharacterRosterRepository 使用显式 characters DB connection，重用既有 MySQL secure connection/prepare/statement/bounds 基础，不接触默认库，TCP 强制 CA/VERIFY_IDENTITY，Windows shared-memory 只允许 localhost。仅 prepare-only ValidateSchema、List(identity)。SQL WHERE 精确四字段；不将 raw client account ID 用作条件，不共享跨 realm/账号的数据或缓存。身份不合法返回拒绝。返回 optional，空 vector 表示合法查询且无记录，超限/坏行/DB 异常 fail closed 而非伪装为空。Limit 65 检测超过本地暂定 64 行限制，不宣称是真实客户端槽位。记录数据仅用于后续列表序列化，不代表成功创建/选择。不会调用于 IO strand（生产 worker/handler 尚待建立）。
- 单元/隔离集成测试在现有 IsolatedMySQL 另建独立 synthetic characters 库，应用 additive migration 两次，建立两账号/多个 realm/region 的合成行和超过限额场景；使用最小权限只读账号（仅该表 SELECT），验证真实 prepared query 正确范围、稳定排序、空与拒绝区别、超限拒绝、非法 UTF8/坏 GUID 拒绝且连接仍可用。所有测试仅 AFModernTest_ 临时库、--no-defaults/--skip-networking。不能触碰实际数据库。与原有 World 和 BNet 完整协议回归一起验证。

## 验收

身份必须由实际 ACK 后 gate 获得；测试用合成可信身份。账号 A 不见 B，也不见自己的其他 Realm/Region；伪造无效 scope 无结果、无意外 SQL 执行；没有角色数据时正确返回空，错误不报告空；权限不足/坏 schema 失败。后续成功列表 codec 需要完整参考字段并以正式目标协议证据升级，当前不开放。

## P4-B3 实测

真实独立 AFModernTest_ MySQL 中另建 synthetic characters 库，pending migration 运行两次、无默认角色，零 GUID 约束拒绝。仅 SELECT 权限账号的 prepared repository 按四字段精确筛选：同一 BNet 的其他 game、相同 game 的其他 BNet、其他 Realm/Region 均不混入；GUID 顺序/slot 排序和中文 UTF8 一致，正确空结果区别于无效身份、65 行超限和四种非法 UTF8/NUL，拒绝后仍可读取正常列表。SELECT-only 账号不能读取 auth 库。专项 1/1（33.60 秒），最终全量协议 20/20（53.13 秒），C++ 全仓样式、该 SQL 文件原生样式规则通过（本项目 main，无需抓取不存在的 origin/master）。测试临时 MySQL 均正常停止；未将迁移应用实际数据库、未提供真实生产角色列表成功报文。
