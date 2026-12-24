# P2-C2D：真实独立 MySQL 8.4.13 迁移事务验证

Windows 本机 MySQL 8.4.13。`tools/forever-protocol/verify_auth_database.py` 生成唯一 ignored `build-forever-auth-dbtest/<random>/data`，`--no-defaults` 明确 basedir/datadir，`--skip-networking --mysqlx=OFF`，`--shared-memory=ON` + 唯一 shared-memory 名称、`--require_secure_transport=ON`。先初始合成 root 并独立设置随机临时密码，再测试；退出时实际 shutdown 所创建的进程。未连接、启动或读写现有 `C:/mysql/data`，无服务注册，测试数据/密码不入库到 Git。

验证中的真实错误已修正：初次 named pipe 被默认 `caching_sha2_password` 拒绝非安全连接 ERROR 2061，改用 [MySQL 官方认可的 Windows shared memory secure transport](https://dev.mysql.com/doc/refman/8.4/en/caching-sha2-pluggable-authentication.html)，未降级密码插件/关闭安全验证。真实 DDL 拒绝 BINARY(256)（长度上限 255，ERROR 1074），已改 `VARBINARY(256)`+exact width CHECK。

最终实际执行 `python tools/forever-protocol/verify_auth_database.py` **exit=0**：加载真实 legacy account base，迁移重复执行 2 次成功，legacy schema/记录保持原样；现代本地身份唯一性、大小写、版本、精确 verifier 长度、显式游戏账号映射及 FK/region 约束，实际两独立 MySQL 连接并发消费结果 [0,1]；过期、撤销、禁用账号拒绝，FK 清理不删除旧游戏账号。输出 `Isolated shared-memory test server stopped.`。

此结果证明 schema +真实 SQL 事务单次消费，未证明 C++ 生产账号/票据数据库 adapter 已接入；实际客户端认证、realm/world session 继续开发。
