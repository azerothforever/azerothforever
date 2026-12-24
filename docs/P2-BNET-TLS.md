# P2-B2A：现代 BNet TLS 传输与后续 protobuf 接入

## 目标

在已经通过 P2-B1 的生产 RPC envelope 解码器上建立真实 TLS transport，随后接入严格类型的 Connect/认证服务。参考 [ForeverCore Session.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/bnetserver/Server/Session.cpp) 的 TLS 后读帧步骤，保留现有 Boost.Asio / OpenSSL 依赖而非另写 TLS 库。当前不启动公共服务、不连接官方服务器、不改变客户端或证书信任设置，不发布或借用任何私钥。

## B2A 实现

- 将 `DecodeRpcFrame` 的 Incomplete 增加 `RequiredBytes`（起始 2、完整 header、完整 header + 有界 payload），不消费输入。重复使用该解析器，不在 transport 再写 wire 解析器。接收缓冲区最大 2 + 65535 + 1 MiB。
- `BnetRpcConnection` 放在 shared/Network，使用 `boost::asio::ssl::stream<tcp::socket>`，由外部已经存在的 TLS context 和 socket 构造。I/O strand 串行访问会话；真实 async_handshake 后才读应用帧；每次按 RequiredBytes 精确读下一段并一帧一帧 dispatch，不在 socket 上裸传凭据。每个握手/完整帧+响应有统一固定期限（不因每个片段延长），超时/畸形/EOF/异常关闭底层连接；关闭时取消 timer。
- handler 接收只在回调期间有效的已校验 `RpcFrame`，返回一个完整的有界 response 供 async_write；返回空或响应畸形时关闭，不伪造成功。默认没有 handler 或身份验证，不新建可接受客户端的服务入口。仅做 transport，不将测试固定响应误作正式 Connect 服务。
- TLS context 使用独立开发配置的证书链和私钥路径，OpenSSL 校验私钥匹配，TLS 1.2+，不关闭 TLS 校验或调低安全等级。真实客户端信任链是 P2-E 验收条件，不能借此跳过。
- 单元测试继续通过；可选真实 loopback TLS integration test（`FOREVER_BNET_TLS_TESTS=ON`），测试证书只在 ignored build dir 生成。测试客户端启用 verify_peer、使用测试证书/localhost hostname verification，验证分片请求、合包第二帧、响应 token、错误 header 关闭，以及不信任证书/超时拒绝。不得写入系统证书库；不记录私钥。

## B2B 后续协议 schema

参考仓库 Client RPC 生成代码基于旧 2.6 protobuf。以已验证的消息字段/schema 为依据，逐步迁移到维护中的库，而非复制旧库或自建完整 protobuf。微软官方 vcpkg baseline [`9eec002df1cd109f8f104cd966a763daf9751489`](https://github.com/microsoft/vcpkg/tree/9eec002df1cd109f8f104cd966a763daf9751489/ports/protobuf) 的 protobuf 6.33.4 port 可作为首个可复现构建候选；使用本机 VS 捆绑 vcpkg、独立 ignored install root，按标准 HTTPS 获取依赖并测试。无需通过 vcpkg 修改既有 MySQL 或系统路径。先验证能力，若网络不可访问则不阻塞 TLS transport。Connect/Logon schemas 从可核验公开代码和目标真实测试逐步实现，不照搬参考版本的私钥、build keys 或网络安全绕过。
