# AzerothForever

AzerothForever 是一个基于 [AzerothCore](https://github.com/azerothcore/azerothcore-wotlk) 的开源 MMORPG 服务端项目，目标是支持采用现代资源格式和网络协议的 **WoW Forever 客户端**，并尽量复用成熟的 C++ 游戏引擎、内容脚本和数据库能力。

## 项目目标

- 支持 WoW Forever 国服客户端：`1.60.1.71619`，产品 `wowf`。
- 适配 CASC、DB2、现代地图、碰撞和寻路数据。
- 实现现代登录认证、服务器列表、世界服通信、角色与对象更新。
- 逐步迁移任务、法术、战斗、装备、副本与社交等游戏系统。

> **开发状态：早期适配阶段。** 当前核心仍以 AzerothCore 3.3.5a 为基线。已验证本机目标客户端版本、CASC 配置及真实 Map.db2 的 WDC5 文件头，尚未实现现代客户端登录、角色创建或进入游戏世界。请勿将当前源码视为已支持该客户端的可玩发行版。

## 技术栈

| 部分 | 技术或实现 |
| --- | --- |
| 服务端 | C++20、Boost.Asio |
| 构建 | CMake |
| 数据库 | MySQL |
| 客户端资源 | 旧版 MPQ/DBC 与开发中的 CASC/DB2 |
| 测试 | C++ 单元测试、独立数据工具测试 |

## 项目结构

```text
AzerothForever/
├── docs/                 开发文档、架构设计、里程碑与验收
├── src/common/           通用网络、加密、配置及工具
├── src/server/apps/      登录服与世界服入口
├── src/server/game/      游戏引擎及核心机制
├── src/server/scripts/   NPC、任务、副本及游戏内容脚本
├── src/server/database/  数据库访问与更新机制
├── src/tools/            地图、碰撞与寻路等数据工具
├── tools/forever-casc/   现代客户端预检与 CASC 探针
├── data/sql/             基础数据库与版本更新
├── modules/              可选功能模块
└── e2e/                  端到端测试框架
```

## 开发路线

| 阶段 | 内容 | 状态 |
| --- | --- | --- |
| P0 | 目标客户端识别与 CASC 读取验证 | 通过（真实 Map.db2 WDC5 文件头） |
| P1 | DB2 数据和现代地图工具 | 进行中（75/81 Map.db2 记录；单 tile 原生地形/碰撞/视线/MMAP 寻路已核验） |
| P2 | 现代登录认证与服务器列表 | 进行中（BNet RPC envelope 与 TLS 回环实测通过，尚不能登录） |
| P3 | 世界协议和角色枚举 | 待开发 |
| P4 | 创建角色、进入地图、移动、重连 | 待开发 |
| P5 | 游戏机制逐步迁移 | 待开发 |

详细设计、技术选型、协议证据、数据库迁移及验收标准见
[开发文档](docs/DEVELOPMENT.md)。功能开发前必须先编写或更新相应文档。

## 获取源码

```bash
git clone https://github.com/azerothforever/azerothforever.git
cd azerothforever
```

开发环境以 C++20、CMake、MySQL 及项目现有依赖为基础。现代客户端适配尚未通过构建与游戏连接验收，因此暂不提供现代客户端服务端部署命令或可玩预编译包。

已提供一个不修改客户端的预检工具：

```powershell
python tools/forever-casc/preflight.py "C:\wow\World of Warcraft"
```

参见 [CASC 工具说明](tools/forever-casc/README.md)。请勿将客户端资源、提取数据、私人配置、密钥或数据库备份提交到仓库。

## 开发规范

- 直接在 `main` 分支开发，保留原始 Git 基线。
- 遵循 Angular 提交规范 + Gitmoji，表情放在冒号之后。
- 提交标题使用英文，正文同时使用英文和中文。
- 逐步实施、逐项验证，不凭猜测迁移版本相关数据或协议。
- 修改源码之前阅读 [AGENTS.md](AGENTS.md) 与 [开发文档](docs/DEVELOPMENT.md)。

示例：

```text
feat(protocol): ✨ add modern character enumeration

Implement the verified character enumeration request and response.

实现经过验证的现代角色枚举请求与响应。
```

## 上游项目与致谢

AzerothForever 继承 AzerothCore 项目的基础源码、游戏引擎和内容贡献，并参考 [ForeverCore](https://github.com/Karrz1/ForeverCore) 及 [Karrz-playerbots-wow-forever](https://github.com/Karrz1/Karrz-playerbots-wow-forever) 的现代客户端适配思路。感谢 AzerothCore、TrinityCore、MaNGOS、SunwellCore、CascLib 及所有开源贡献者。上游作者、版权声明和源代码许可证均予以保留。

- [AzerothCore](https://github.com/azerothcore/azerothcore-wotlk)
- [ForeverCore](https://github.com/Karrz1/ForeverCore)
- [CascLib](https://github.com/ladislav-zezula/CascLib)
- [原始作者清单](AUTHORS)

## 开源许可与声明

本仓库根许可证为 GNU GPL v2，具体文件、组件和第三方依赖适用其各自的许可声明。详见 [LICENSE](LICENSE) 与各源码文件中的版权声明。

本项目不是 Blizzard Entertainment 的官方产品，也不代表其授权或背书。项目用于技术研究、学习及经授权的本地测试，不提供客户端资源或官方服务账号。


### 现代独立登录服务（开发阶段）

已实现并验证 `bnetserver` 的 BNet v2 / HTTPS SRP2 / MySQL 持久化票据链路，允许明确配置的本地 127.0.0.1 双监听器，严格 TLS 与数据库权限。独立子进程、合成账号与隔离 MySQL 8.4 的真实回环测试通过。构建、配置及验证细节见 [P2 独立登录服务开发文档](docs/P2-BNET-SERVER.md)。当前尚未验证正式 1.60.1.71619 客户端登录、Realm 选服或进入 World；不使用安全绕过。

现代 Realm 发现的只读 v2 服务和账号/版本选择也已实现；当前显式 metadata 才能出现在离线列表，默认不提供虚构在线 Realm，World join 尚未启用。详见 [P2 Realm 开发文档](docs/P2-REALM-DISCOVERY.md)。

独立登录服务的 Realm 元数据使用额外的 [增量迁移](data/sql/updates/db_auth/2026_12_24_01.sql)，默认空表，启动时最小权限只读加载；目标 71619 配置 ID 与区映射经过实际客户端 CASC 核验，显式离线目录在隔离 MySQL 中通过真实进程测试。
