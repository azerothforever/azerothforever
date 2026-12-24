# P2-A1：完整现有核心 Windows Release 编译验收

实际本机 Windows x64 MSVC/CMake，MySQL 8.4.13 SDK、Boost 1.81、OpenSSL 3.6.5。`build-forever-server` 中 authserver + 完整 worldserver 静态 Release 已编译；worldserver 后台构建状态 `exit=0 2026-12-24T08:58:30.9939769+08:00`。产物 `build-forever-server/bin/Release/worldserver.exe` 22,308,864 bytes。此前 `BOOST_ASIO_NO_DEPRECATED` timer cancel 编译错误已修复（4f77c35）。

```powershell
cmake --build build-forever-server --config Release --target authserver
cmake --build build-forever-server --config Release --target worldserver
.\build-forever-server\bin\Release\worldserver.exe --version
```

真实 `worldserver --version` 输出 `AzerothForever rev. 4f77c356f3bc ... (main branch) (Win64, Release, Static)`，exit=0。源码确认 `--version` 在连接数据库之前提前退出；未启动服务器、未连接或修改现有 MySQL data。已验收的是现有核心编译与启动版本自检，不代表目标现代 71619 已登录、进世界或可游玩，现代 auth/realm/world 协议适配继续按 P2-P5。

2026-12-24 09:19:38 +08 增量重编共享 BNet notification batch 修改后，authserver/worldserver Release 均 `exit=0`；两次 `--version` 实际输出 `AzerothForever rev. 06f87a95a228+`，退出码均 0，仍未连接数据库。
