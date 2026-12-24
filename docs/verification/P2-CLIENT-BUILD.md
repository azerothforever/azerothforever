# P2 目标现代客户端身份 gate 验收

实际本机安装 wowf、zhCN。`C:/wow/World of Warcraft/_forever_/Wow.exe` 文件版本 1.60.1.71619，PE COFF Machine=0x8664 (x64)，不读取/修改其他客户端内容。参考固定 ForeverCore 719197e `ClientBuildInfo.h` 的 program `WoW` 与 Windows x64 platform `Wn64`，以及 `AuthenticationService.cpp` / `Session.cpp` 的 application_version uint32。真实 71619 登录报文字段仍需实际客户端确认。

新增 `ForeverClientBuild.h`，严格 uint32 target 71619，明确区分安装 product wowf 和 BNet program WoW，仅接受目标 x64/zhCN。旧 build 71542、12340、被截断的 16 位 6083、错误 program、平台或 locale 都被拒绝。身份 gate 成功不等于认证账号、发票据或登录 world。

`cmake --build build-forever-protocol --config Release --parallel 2`，`ctest --test-dir build-forever-protocol -C Release --output-on-failure`；3/3 通过，含 frame、client build 与 TLS loopback。此 gate 尚待后续 Logon service 调用，未宣称实际客户端通过认证。
