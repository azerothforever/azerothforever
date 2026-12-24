# P2-B1：BNet RPC envelope 验证

公开参考固定 [Session.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/bnetserver/Server/Session.cpp) 与 [rpc_types.pb.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/proto/Client/rpc_types.pb.h)：大端 2 字节 header length，header 的 service_id/token 为必需，payload size 限制 1 MiB；method_id/status 为 varint，service_hash 为小端 fixed32。参考代码仅用于结构证据，当前解码器为独立实现。

```powershell
cmake -S tools/forever-protocol -B build-forever-protocol -G 'Visual Studio 18 2026' -A x64
cmake --build build-forever-protocol --config Release --parallel 2
ctest --test-dir build-forever-protocol -C Release --output-on-failure
```

测试直接编译 production `src/server/shared/Network/BnetRpcFrame.cpp`，无需数据库、CASC 或客户端资产。根 CMake 亦可选择 `-DFOREVER_PROTOCOL_TESTS=ON`。实测 Release CTest **1/1 passed**，核心两个文件 C++ 风格检查通过。

覆盖：

- 真实 reference wire field numbers 的合成请求/响应 fixture，以及 token=300、service_hash=0x12345678；字段和 payload 精确解码。
- 每个字节边界截断的分片、双帧合包且仅消费第一帧、零长度 payload、大端跨 255 字节的 header。
- 未知 wire 0/1/2/5 字段逐项跳过，1 MiB payload 恰好允许。
- 空 header、缺必需字段、超上限、uint32/uint64 溢出、截断 varint/fixed32/未知长度字段、错误 wire、重复 token、group、非法 field 0 拒绝，不给调用方可消费或可读取的 payload。

输入未连接 TLS/客户端，未涉及账号、密码、票据或真实身份。P2-B1 是 production envelope 组件的独立验证，后续需实际 TLS transport、服务 schema、版本凭据与本地测试账号的认证集成；参考 71542 并非目标 71619，不标记登录已支持。
