# P2-D / P3-B — 现代 Realm 发现、授权与 World join 边界

## 参考与证据范围

主参考为用户指定项目的公开现行实现 `Karrz1/ForeverCore@719197e`；固定追踪以下源文件，保留 TrinityCore/参考署名，独立实现可验证的 wire schema 与状态，不复用旧 protobuf 运行时或任何密钥：

- `src/server/proto/Client/api/client/v2/game_utilities_service.pb.h/.cc`：GameUtilities v2 original hash **0x5DBB51C2**，method 1 ProcessTask / method 2 GetAllValuesForAttribute（method id 的低 30 bit）。ProcessTaskRequest repeated attribute=1、payload=2；Response repeated result=1。GetAllValues request attribute_key string=1、response repeated Variant=1。
- `src/server/proto/Client/api/common/v2/attribute_types.pb.h`：Variant oneof bool=1/int64=2/double=3/string=4/blob=5/uint64=6；Attribute name=1、value=2（按原字段定义）。正式采用 maintained protobuf 33.4 生成并链接静态库。
- `src/server/bnetserver/Services/GameUtilitiesService.cpp`：按已认证会话调用；命令名有版本后缀/可能的附加关联后缀；RealmListTicket 的身份 JSON 与 client information、RealmList、RealmJoin、BleepProxies、SuperDistrictList、LastCharPlayed 顺序。参考 build 71542 不代表目标 1.60.1.71619 已实测。
- `src/server/proto/RealmList/RealmList.proto`、`src/server/shared/Realm/RealmList.cpp`、`ClientBuildInfo.h`：identity 固定32位 gameAccountID + region；ClientInformation 的 versionBuild/platform/platformType/clientArch/type 等独立字段；RealmListUpdatePart、RealmEntry、CharacterCount、地址列表与 realm join JSON；参考 FourCC 分别 Wn64 / Win / x64，type 的 WoW 和 WoWC 是不同变体，zhCN locale 并不能证明是哪一类。仅认可已知结构，必须绑定精确 71619；实际客户端 variant 和合法 trust 未验证。

## P2-D1：只读发现服务

1. 先实现 GameUtilities v2 typed wire、严格解析及鉴权在 `ModernBnetSession` 内的独立分派。不在未 Connect/未完成 SRP+一次性登录票据的连接返回 realm 数据；每次重新读当前已授权 game mapping，选择必须是同一 BNet 账号真实授权的 game id/region，禁用、锁定、ban/变更后 fail closed。限制请求 payload、属性数量/名称大小、JSON blob、重复属性、多个 command、额外未知值；不把无类型字段/错误 variant 当作有效命令。只接受明确已支持命令和可验证的关联后缀，不做模糊前缀匹配。
2. Realm ticket identity/client information 使用严格前缀的 JSON、精确 target version（1.60.1.71619）、已知平台/体系结构及 32-byte client secret shape；type 是独立于 BNet program 的信息，不假设两者相同、也不将 realm ticket marker 作为凭证。先将选择绑定当前认证连接与 game id、region，禁用/撤销/断连即无权；不将 client secret 写日志/数据库，当前只读发现无需长期保留 secret。真实 client variant/trust 尚未证明，禁止据此发 World join grant。
3. Catalog 默认空，不凭空创建在线 realm。显式传入只读配置数据；必须包含复核的 region、battlegroup、realm id、build、name、cfg/locale/content-set 字段，严格检查地址唯一性、字段长度、范围，并精确筛选目标 build/授权区域；未知 build 不回退，未验 World 的 realm 一律 offline（或不显示），不生成虚假角色计数。Realmlist DB 接入另设 migration 或有文档的只读查询，不自动修改原数据库。首先用测试注入合成 offline catalog，正式服务默认空无 realm。
4. 同参考 wire envelope：带前缀的 JSON（例如 JSONRealmListUpdates、JSONRealmCharacterCountList、JSONBleepProxyList、JSONSuperDistrictList）UTF-8 + 结尾 NUL，4 字节 LE 未压缩长度 + zlib stream；严格长度、压缩/解压边界、防巨量 blob，使用标准库/已有 zlib SDK，不自写压缩。没有授权角色计数来源时只返回空列表，不能伪造角色或真实超级区信息（依据目标 DB2 的 Cfg_SuperDistrict/Cfg_ContentSet 等后续接入）。LastCharPlayed 无证据返回空结果/明确未实现，不回退任一 realm。Bleep proxy 无实际服务只返回空列表。
5. 单测构造官方 protobuf 消息、独立 wire 字节 fixture、独立解压+JSON 解析，验证正确字段和失败边界；真实 TLS v2 synthetic 登录后调用 utilities，验证未认证/错误账号/region、重复属性、不同 build、无选中账号、撤销和 unknown command，严格拒绝 RealmJoin，空列表不能被误认为真实可玩 realm；随后实际 standalone 隔离 MySQL 测试继续稳定。

## P2-D2：数据与授权接合

- 评估本地目标构建文件中 Cfg_SuperDistrict、Cfg_Regions、Cfg_Categories、Cfg_ContentSet、Cfg_Languages、Cfg_Configs；只读提取证据并记录实际 id/版本；不能从 71542 直接硬编码或假装 71619 的配置。显式配置 realm 描述，未通过 World 认证/健康状态不得设 online；通过 SQL schema 验证、最小权限、隔离 fixture、legacy 行无改变。
- World join grant 是后续跨服务的一次性真实授权（游戏账号/id/region/realm/build/variant/session 配对及过期），不能把 RealmListTicket marker 或 BNet session key 直接作为 World 登录授权。仅测试合成密钥和明确本地信任；正式客户端缺合法认证材料时拒绝 Join，不添加 SkipBuildAuthKeyCheck、参考私钥或客户端 patch。
- P3-C 接合法 build-variant auth 及已认证单次 grant；先验证握手签名和 AEAD 计数，再在已授权状态进字符/地图，未验证的 world opcode 或 payload 不送 legacy packet handler。见 P3-WORLD-PROTOCOL.md。

## 验收标准

P2-D1 只声称独立 wire/只读列表/权限状态与 synthetic TLS 回环。P2-D2 真实进程 + 隔离 MySQL 的 realm 配置与权限实测后，方可声称现代 realm 发现过程在本地可运行；真实 71619 客户端连接、选择 Realm/进入 World 均需各自证据，未验证不得宣布完成。


## P2-D1 实测（2026-12-24）

已生成官方 Protobuf 33.4 typed GameUtilities v2（hash 0x5DBB51C2, methods 1/2），独立 wire 字节 fixture 校验 field/tag。接入 per-connection BNet session：未登录拒绝，每次重新读取数据库授权 game mapping；identity 精确匹配 id/region，client information 按参考自定义 JSON 数字 byte array（32-byte，非 base64）、精确 1.60.1.71619、Wn64/Win/x64/zhCN，区分已知 WoW/WoWC 类型但不视为已通过 World trust。拒绝重复属性、未经授权账号、错误 build/arch、无效 secret、非预期 payload；选择失效时拒绝，不把参考 realm marker 作为可转移凭证。

原生 zlib（系统库或仓库原有实现）4-byte little-endian 长度、UTF-8 JSON + NUL、标准压缩。显式合成 offline realm catalog、区/地址过滤、CharacterCount/无实际代理为空、SuperDistrict 禁登录；独立进程无配置时返回空目录。没有真实 World grant；RealmJoin 返回明确 NotPermitted，未伪造角色或 join secret。

验证：原生 realm wire/独立 zlib 解压 JSON/授权状态通过；真实 BNet TLS + HTTPS synthetic 登录后能完成 realm discovery、选择及 offline list；实际 standalone 隔离 MySQL 进程验证默认空 catalog、当前授权、拒绝 join 与票据重放。专项 3/3（26.14 秒），完整 Windows Release CTest 17/17（39.31 秒）。下一阶段将本地 71619 已验证的 8 组 SuperDistrict/ContentSet 映射与显式数据库 Realm metadata 接合；仍不可宣称正式客户端选服/进入 World。
