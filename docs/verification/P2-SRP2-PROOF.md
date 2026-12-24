# P2-C1：现代 SRP2 密码证明原生验证

参考 ForeverCore 719197e `SRP6.cpp` / `SRP6.h` 中 BnetSRP6v2<SHA256> 的实际协议结构，使用现有 OpenSSL 3.6.5 提供的 PBKDF2-HMAC-SHA512、CSPRNG、BN 恒定时间模幂及 CRYPTO_memcmp。保留 2048-bit 公共组、15000 次迭代、正负大端 x 解释与 wire proof 编码。两套独立 Python 合成向量与原生 verifier、B、M1/M2 精确匹配，随机 salt 与挑战 B 不重用。无效 A、篡改 M1、重复成功/失败挑战和零 verifier 拒绝，消费及异常时清除秘密；固定 b 入口仅编译在测试宏下。

实际 Windows x64 Release 原生编译与 CTest 4/4 通过：bnet_rpc_frame、forever_client_build、bnet_tls_loopback、bnet_srp2_proof。总耗时 16.16 秒（本机同时编译 worldserver 与 protobuf）。复验于 2026-12-24 08:45 (UTC+08) 前完成。

```powershell
cmake -S tools/forever-protocol -B build-forever-protocol -DFOREVER_BNET_SRP_TESTS=ON
cmake --build build-forever-protocol --config Release --target forever_srp2_test
ctest --test-dir build-forever-protocol -C Release -R bnet_srp2_proof --output-on-failure
```

这是现代 SRP2 独立密码证明组件的实际验收，非服务端完整认证；尚未集成 HTTPS login、账号数据库、票据/Realm 或真实 71619 客户端。
