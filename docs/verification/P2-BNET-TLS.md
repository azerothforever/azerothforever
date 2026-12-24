# P2-B2A：真实 TLS RPC transport 验收

## 服务端编译基线 P2-A

本机 MySQL Community Server SDK 8.4.13 (`C:/mysql/include/mysql.h`、`C:/mysql/lib/libmysql.lib`)、Boost 1.81.0、OpenSSL 3.6.5，Visual Studio 18 2026 x64 Release，独立 `build-forever-server` CMake 配置 APPS_BUILD=all 成功。实际 `authserver` 编译链接成功，并运行 `authserver.exe --version`，退出码 0，输出 `AzerothForever rev. ba0da94ee8cc (main branch) (Win64, Release, Static)`；此命令在数据库初始化前退出。它是既有 legacy authserver，不能登录 71619。完整 worldserver 编译开始后电脑执行连接短暂断开，保留增量产物并继续，不宣称已构建。

## TLS 回环复现

```powershell
$root = (Get-Location).Path
$dir = Join-Path $root 'build-forever-protocol/tls-test'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$cert = Join-Path $dir 'test-cert.pem'
$key = Join-Path $dir 'test-key.pem'
& 'C:\Program Files\OpenSSL-Win64\bin\openssl.exe' req -x509 -newkey rsa:2048 -keyout $key -out $cert -days 1 -nodes -subj '/CN=localhost' -addext 'subjectAltName=DNS:localhost'
cmake -S tools/forever-protocol -B build-forever-protocol -G 'Visual Studio 18 2026' -A x64 -DFOREVER_BNET_TLS_TESTS=ON "-DFOREVER_TLS_TEST_CERT=$cert" "-DFOREVER_TLS_TEST_KEY=$key" '-DBoost_DIR=C:/local/boost_1_81_0/lib64-msvc-14.3/cmake/Boost-1.81.0' '-DOPENSSL_ROOT_DIR=C:/Program Files/OpenSSL-Win64'
cmake --build build-forever-protocol --config Release --parallel 3
$env:Path = 'C:\Program Files\OpenSSL-Win64\bin;' + $env:Path
ctest --test-dir build-forever-protocol -C Release --output-on-failure
```

测试 cert/key 为 ignored 目录的一天有效自签名测试凭证，只用于同进程 loopback 信任验证；不要用于生产或提交。没有添加系统信任或改客户端。

## 验收结果

```text
bnet_rpc_frame ............ Passed 0.01 sec
bnet_tls_loopback ......... Passed 6.07 sec
100% tests passed, 2/2
```

- 生产 `BnetRpcConnection` 和 `BnetRpcFrame` 源码真实编译、链接 Boost.Asio 与 OpenSSL，TCP 仅绑定回环临时端口。
- 真实 TLS 握手成功，客户端 verify_peer + hostname verification，协商版本不低于 TLS1.2。分片与一次写入的合包各完整返回预期 token；只 dispatch 3 次。
- 畸形 header 被关闭，不受信任证书与不匹配 hostname 均拒绝。缺失 TLS handshake 和仅发半个 RPC frame 都在各自固定 3 秒期限后被关闭。没有无认证的正式服务响应；测试 handler 仅返回合成 envelope。
- 四份核心源码针对性 C++ 规范检查通过。
- 官方 vcpkg baseline `9eec002d` 对应 protobuf 6.33.4，实际尝试在独立 build 目录安装；GitHub:443 连接失败，registry 未完成下载，下一步重试并继续可独立的 Connect/schema 与 build profile 开发。不回退到参考仓库旧 protobuf 或降低 TLS 校验。

尚未使用目标真实客户端、Modern account/Realm 或生产登录服务，P2-B2B/后续阶段待实现。

实际 worldserver 集成编译发现根工程启用 `BOOST_ASIO_NO_DEPRECATED`，旧 timer `cancel(error_code)` 不可用。改用非弃用 `cancel()` 并保留关闭异常安全；独立 TLS 测试增加同宏后重新编译，2/2 通过，继续 worldserver。
