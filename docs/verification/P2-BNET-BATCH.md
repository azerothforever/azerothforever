# P2-B2C1：真实 BNet TLS 双帧通知/应答边界验证

参考 `ForeverCore@719197e Session.cpp` 的 SendRequest/SendResponse 及 v2 authentication listener，合法现代 RPC 调用可发出通知+应答两个帧。原 BnetRpcConnection 扩展 handler 明确区分 nullopt（关闭）、engaged empty（已识别 ACK 无应答）与非空 reply；最多 2 个完整 envelope，批量大小严格上界，逐个使用生产 DecodeRpcFrame，整批拒绝且不先发送有效部分。已处理输入/输出清除、关闭后析构清除，原 TLS 强信任及超时不变。

Windows Win64 Release 原生实测真实可信 TLS 多帧 batch 完整传输；服务端识别合法 Synthetic ACK 无输出并继续下一请求；有效帧 + 错误尾随整个拒绝；3 帧超限整个拒绝。保留原分片/合包、非法输入关闭、错误证书/hostname 拒绝、静默 TLS 与部分 RPC 超时覆盖。完整 8/8 CTest 通过，总 15.55 秒（TLS transport 6.12 秒）。仍为 transport 层合成 fixture，真实 protobuf Connect/Auth session 待官方 SDK 编译验证。
