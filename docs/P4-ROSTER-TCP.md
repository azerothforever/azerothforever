# P4-B4 角色列表的有界认证 TCP 联调（2026-12-24）

## 目标

P4-B2 已把身份绑定交接到 ACK 后 GCM handler；P4-B3 只读库通过真实隔离 MySQL。为了在 IO strand 不执行 DB，同一 TCP 连接每次至多派发一个有界已认证 gameplay job。用真实合成 proof + 持久授权消费 + ACK/GCM + 只读角色 scope 完成闭环，保留生产未开放。参考真实客户端角色成功列表包含大量字段（地图、装备、外观、条件、角色限制、邮件等），当前元数据不够，禁止伪造。测试专用显式字节 opcode/result，不注册实际 71619 opcode。

## 设计

- ModernWorldConnection 在 strand 完成 GCM Open、取得已认证 WorldIdentity copy，复用 BoundedDispatch，限额满时关闭。工作线程只接收复制身份和独占 plaintext，不调用 gate/socket、不留 IO 锁，完成后 post strand，再执行 Seal/Write。每连接等待该次结果才读下一帧，保序。重设原 timeout 覆盖排队与执行；取消后未开始的 callback 跳过，已执行只读 job 允许返回但绝不发送到关闭连接，及时 wipe plaintext/response；无效 handler/例外或队列满 fail closed。后续真实写入必须单独设计事务/期限/幂等策略。
- 原有 synthetic echo fixture 继续；增加认证后工作线程排队容量、取消、active timeout、无晚发送的真实 TCP 测试。使用同一个 bounded dispatch pool，不增加线程。
- 隔离 test_roster_fixture 另为实际 DB synthetic Bnet/game scope 增加已知合成名字行，并在其他 realm/account 放排除行。双 TCP grant 竞争唯一通过 ACK/GCM 的会话使用独立 SELECT-only characters repository，测试专用 4-byte roster 请求只允许空 payload；handler 以传入身份调用 List，返回测试专用响应（不声称是客户端 wire），真实验证期望名字和跨 Realm 排除。额外 account ID payload 拒绝，不执行 DB 查询；重放仍消耗失败。
- 无真实客户端连接/生产端口、无新 DB 写入或密钥，使用 AFModernTest_ 隔离数据和合成随机 proof/signature。

## 验收

原有 20 项协议回归继续通过；真实合成 TCP workflow 和只读 repository 值匹配、拒绝错误账号 payload、队列满/queued timeout 跳过、running timeout 不产生响应，C++ 样式检查。未完成实际客户端 opcode、合法认证、完整 roster 编码或角色进入世界；继续按 P4/P5 数据和协议计划。

## P4-B4 验收

复用 BoundedDispatch：ACK 后认证身份与 GCM plaintext 由 worker 处理，strand 只接收完成结果并加密；每连接保序，满载拒绝、queued timeout 跳过、active timeout 关闭并丢弃结果。真实 TCP local fixture 新增三种 gameplay 超时/容量回归（2.62s）；独立 MySQL durable grant 两连接竞争唯一胜者，使用 SELECT-only characters repository 按其完整身份查询并在 GCM 中得到精确合成 roster（排除其他账号和 Realm）；插入客户端额外 account bytes 触发拒绝且 query count 保持 1，重放亦拒绝。全量 CTest 20/20（51.86 秒），C++ codestyle 通过，临时 MySQL 正常停止。专用测试字节 opcode/result，不真实 71619 列表/认证。
