# P2-C2C1：现代 HTTPS 登录 JSON 路由原生校验

以公开固定参考 ForeverCore 719197e `Login.proto`、`LoginRESTService.cpp`、`LoginHttpSession.cpp` 和 `ProtobufJSON.cpp` 的字段名、类型、实际路径及 enum 字符串为依据。使用既有 Boost 1.81 Beast HTTP/Boost.JSON、生产 LocalLoginService 与 Srp2；登录表单与 challenge、独立客户端随机 proof、M2、短期 ticket、受保护 gameAccounts 列表只读授权、消费后拒绝全部通过。无效/重复字段、明文 password fallback、错误 proof 格式并丢弃 session、未知账号、过期、未知路径/方法、超 body 上限、来源/账号 429（不信任伪造转发头）均实测拒绝。

保护：HTTPS origin 明确传入，响应 no-store、JSESSIONID Secure/HttpOnly/SameSite=None，消费/异常清除 cookie，ticket 临时值清零；账号和来源限流 map 有界。没有公网 listener，测试直接调用生产 router，TLS 实际连接层下一步独立验证；不连接真实数据库、客户端或官方认证。

Windows x64 Release: 相关 SRP2/local login/router 原生重建、CTest 7/7 通过，8.82 秒（bnet_login_http_router 0.60 秒）。

```powershell
cmake -S tools/forever-protocol -B build-forever-protocol -DFOREVER_BNET_HTTP_TESTS=ON
cmake --build build-forever-protocol --config Release --target forever_login_http_test
ctest --test-dir build-forever-protocol -C Release -R bnet_login_http_router --output-on-failure
```

尚未证明实际目标客户端的 HTTPS/Realm 登录可用；本地合成账号与动态 proof 路由验收仅为现代认证的一步。
