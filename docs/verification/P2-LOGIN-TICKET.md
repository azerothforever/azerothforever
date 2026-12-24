# P2-C2A：现代本地登录票据验证

`LoginTicketStore` 与 `OpaqueToken` 使用现有 OpenSSL RAND_bytes 160-bit 随机与 SHA256 摘要，返回参考 `TC-` + 40 uppercase hex。进程内仅保存 digest、account id 与过期时间，未保存明文；有界、短时、mutex 内取出并清除，单次消费。只读 Lookup 可用于后续 game accounts，Lookup 不视作 BNet authenticated 或 world session。

Windows x64 Release 原生测试 5/5 通过（bnet_rpc_frame、forever_client_build、bnet_tls_loopback、bnet_srp2_proof、bnet_login_ticket），总耗时 9.60 秒。随后随机串分配顺序加固并复验 bnet_login_ticket 1/1 通过。验证账号绑定、随机格式、篡改和错误类型、准确过期、容量、撤销、并发恰好一次消费与重放拒绝。

```powershell
cmake -S tools/forever-protocol -B build-forever-protocol -DFOREVER_BNET_LOGIN_TESTS=ON
cmake --build build-forever-protocol --config Release --target forever_login_ticket_test
ctest --test-dir build-forever-protocol -C Release -R bnet_login_ticket --output-on-failure
```

此组件不创建或验证账号本身，仅接受经过上层 SRP 成功校验的本地 account id。生产跨进程/事务化数据库、HTTPS、BNet VerifyWebCredentials 与真实客户端登录尚未接入。
