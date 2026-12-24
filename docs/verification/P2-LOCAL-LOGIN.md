# P2-C2B：本地真实随机 SRP2 → 一次性登录票据

实际接入 `LocalLoginService`、生产 `Srp2`、`LoginTicketStore`。本地账号查找/启用状态由线程安全 callback 提供，测试使用纯合成账户，并非读写 MySQL 或官方登录服务。固定本地区域 `NAME@LOCAL`，非本地域、无效身份拒绝。合法未知/禁用账号使用同形 dummy challenge、稳定 HMAC 假 salt 和随机 B，不可能发真实 ticket。

真实随机服务端挑战，测试客户端使用 Boost.Multiprecision 独立计算 SRP2 client proof（不同于生产 OpenSSL BN 路径），实际验证 M1→M2→短期票据，并确认绑定账号、单次消费。错误 proof 及重复挑战、跨账号混用、准确过期边界、容量、未知/dummy、挑战后禁用账号或更换 verifier、并发同一挑战恰好一次通过、票据关联账号禁用后撤销，全部实测通过。

Windows x64 Release 独立原生 CTest 6/6 通过：bnet_rpc_frame、forever_client_build、bnet_tls_loopback、bnet_srp2_proof、bnet_login_ticket、bnet_local_login。真实随机登录测试耗时 1.94 秒，全套 8.27 秒。

```powershell
cmake -S tools/forever-protocol -B build-forever-protocol -DFOREVER_BNET_LOGIN_TESTS=ON
cmake --build build-forever-protocol --config Release --target forever_local_login_test
ctest --test-dir build-forever-protocol -C Release -R bnet_local_login --output-on-failure
```

该验收是进程内真实动态本地证明及票据状态集成；尚未开 HTTPS listener、接入实际数据库、BNet VerifyWebCredentials 或真实客户端。跨进程 ticket 持久化与实际 realm 授权仍需完成。
