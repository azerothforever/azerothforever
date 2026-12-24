# P2-B2B：protobuf schema、Connect service 与目标 build 身份校验

## 参考、身份与安全边界

目标本地 `C:/wow/World of Warcraft/_forever_/Wow.exe` 实测文件版本 1.60.1.71619、PE machine 0x8664 (x64)、安装产品 wowf、zhCN。参考 [ForeverCore@719197e ConnectionService.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/bnetserver/Services/ConnectionService.cpp)、[connection_service.pb.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/proto/Client/connection_service.pb.h)、[rpc_types.pb.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/proto/Client/rpc_types.pb.h)、[ClientBuildInfo.h](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/server/shared/Realm/ClientBuildInfo.h)。参考认证 `application_version` 是 uint32 且在 `Session::OnLogon` 保存；程序标识 `WoW`、x64 Windows `Wn64`（不同于安装产品 wowf）。这些字段实际 71619 的 wire 尚需真实测试证实，当前 gate 只允许此目标组合且不授予账号、票据或世界会话。

## 维护依赖

`vcpkg` 官方 baseline 9eec002d 两次因 GitHub:443 registry 拉取失败。官方 codeload 端点已验证可达，允许从固定公开源码独立构建同一 protobuf C++ 6.33.4（源码版本 tag v33.4 / commit `edaa823d8b36a8656d7b2b9241b7d0bfe50af878`），其官方 `cmake/dependencies.cmake` 指定 abseil-cpp 20250512.1 / commit `76bb24329e8bf5f39704eb10d21b9a80befa7c81`。仅在 ignored `build-forever-protobuf` 目录下载源码归档、核对来源/hash、解压、配置 `protobuf_BUILD_TESTS=OFF`、静态 runtime，`FETCHCONTENT_SOURCE_DIR_ABSL` 指向固定本地源，安装也仅到 ignored prefix。若不可达继续独立 build gate，不能降级旧 library；兼容 schema 应再用同版本 protoc 生成并编译。

## Connect 最小实现

- 依据 reference `Header` 与 `ConnectRequest` / `ConnectResponse` 的确切 protobuf wire fields 建立自用 `.proto` subset（proto2、保留 field number/type/default/required）。覆盖必要的 `ProcessId`、`SemanticVersion`、`ClientSdkVersionInfo`、`BoundService`、`BindRequest`。不自造或假设未知的认证/游戏 payload。reference connection service original hash `0x65446991`、method Connect=1、KeepAlive=5，`ServiceDispatcher` 注册 OriginalHash；响应 envelope service_id=0xFE，token 对应请求，必要时 size、status、ciid。
- `ConnectService` 实现 per-connection 仅运输层的初始协议状态。支持 bindless Connect：验证 protobuf 必需字段，拒绝绑定非空服务列表和不支持的 bind 模式；生成/回显合法传输级 ProcessId 与 `ciid`，返回真实 server time。仅成功 Connect 后允许空 KeepAlive；重复 Connect、未知路由、畸形 protobuf、未 Connect 的 KeepAlive 均 fail closed。不认证帐号、不提供任何密钥、不创造 Realm 或 world session。
- 开发参考字段的 wire fixture，借标准 protobuf library 编译、序列化和解析响应，与原生产 RPC envelope 解码器及真实 TLS transport 集成验证。选择 `FOREVER_BNET_CONNECT_TESTS=ON` 以独立依赖和 CMake target 编译，不让默认 legacy/worldserver 构建依赖未安装 protobuf。纯 build identity gate 可独立编译，等待实际 Logon 证据再接到认证服务。
- 不为校验提供捷径：现代 logon build 参数 uint32，拒绝 71542、build 截断值 6083、12340、错误程序/locale/platform。其余平台或地区待真实证据，明确是当前本地目标的严格配置，不把 `wowf` 当作 BNet program、不自动通过认证。

## 验收

原 native protocol CTest 继续通过；新增 build gate 测试；Connect fixture 必须验证实际生成的 protobuf 字段、响应 token/ciid/server/client IDs、正确状态迁移及拒绝路径。若 C++ protobuf 尚未构建，先提交已验证独立成果，schema/服务代码不伪称通过。现代用户账号/客户端 TLS 信任链/Realm 登录均尚未通过，保持 P2 未完成。

## Windows 验证（2026-12-24）

官方 Protobuf 33.4.0 源码 commit edaa823d8b36a8656d7b2b9241b7d0bfe50af878，Abseil commit 76bb24329e8bf5f39704eb10d21b9a80befa7c81，Win64 Release 构建及 SDK 安装成功，protoc --version 为 libprotoc 33.4。实际生成 C++ proto、链接官方库，Connect/KeepAlive native 与真实可信 TLS loopback 专项 2/2（0.10 秒）。负面测试含非法 protobuf/空字段、错误路由和状态。此阶段尚不等同正式客户端登录；v2 Logon/HTTPS 整合单独验证。
