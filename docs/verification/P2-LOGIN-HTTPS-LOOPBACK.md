# P2-C2C2：真实 TLS HTTPS 登录回环验收

`LoginHttpsConnection` 独立 accepted socket TLS session 使用 Boost.Beast SSL stream、已有 `ConfigureServerTls` TLS1.2+，strand、握手与读写截止时间、header/body 8192 bytes、有限 buffer 和最多 32 requests/连接。它不开放生产监听、不安装/修改系统或客户端信任。测试在 localhost 临时端口使用测试专用证书，客户端启用 verify_peer 与 hostname 验证。

实际 HTTPS 客户端通过可信 TLS、GET login form、POST SRP challenge、独立 Boost multiprecision client 动态 M1、服务端 M2 到 `TC-` ticket、Basic 授权 game accounts 全链成功。错误密码/重放、已消费票据、超大请求、明文 HTTP、不可信证书、hostname 不匹配、不完整 TLS 后 HTTP 请求超时、静默握手超时均拒绝。响应 no-store、输入与响应 body 已处理后清理，未存储/记录合成 ticket 明文。

Windows x64 Release 原生 CTest **8/8** 全通过，总耗时 15.00 秒，`bnet_login_https_loopback` 6.48 秒。实际可信 TLS HTTP 回环，不仅 mock router。仍为合成 local 账号映射与进程内 ticket；真实数据库、BNet 会话与 Realm、71619 客户端登录未验收。

```powershell
cmake -S tools/forever-protocol -B build-forever-protocol -DFOREVER_BNET_HTTPS_TESTS=ON -DFOREVER_TLS_TEST_CERT=<test cert> -DFOREVER_TLS_TEST_KEY=<test key>
cmake --build build-forever-protocol --config Release --target forever_login_https_test
ctest --test-dir build-forever-protocol -C Release -R bnet_login_https_loopback --output-on-failure
```
