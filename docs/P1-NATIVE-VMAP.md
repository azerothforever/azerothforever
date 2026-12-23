# P1-V3：核心原生 assembler 的单实例验证

已有输入：真实 M2 模型 FileDataID 7549691 的 raw VMAP048 文件（744 字节）独立读回通过。接下来验证当前项目 TileAssembler 原生程序，而非使用自制 verifier 假定可加载。

## 构建边界

本机 VS 2026、CMake 4.5.2、OpenSSL-Win64 和 Boost 1.81 已发现，MySQL 未在常用安装路径发现。当前根 CMake 无条件 find_package(MySQL REQUIRED)，而 src/server 和 deps 已经只在服务端或 dbimport 需要时引入数据库。将根 MySQL 查找条件与现有数据库条件对齐，地图工具独立构建无需 MySQL，服务器/dbimport 仍必须找到 MySQL。不得写伪 MySQL 头或禁用服务器依赖。

使用独立 `build-forever-native`，`APPS_BUILD=none`、`TOOLS_BUILD=maps-only`、`BUILD_TESTING=OFF`，只编译 `vmap4_assembler`，不构建/启动完整世界服，不安装系统服务。依据实测处理版本工具链和依赖问题，避免改动无关模块。

## 实例产物

选取真实 obj0 中引用 M2 7549691 的一条 MDDF，读取原始 instance UniqueId、位置、旋转、scale，依当前 Doodad::Extract 约定生成单条 dir_bin：mapID=0,tileX=32,tileY=48,flags=MOD_M2(1),NameSet=0,UniqueId,位置轴变换(z,x,y),旋转原序、scale/1024,实际 raw 文件名长度和名称。单实例范围允许保留原始唯一 ID，后续全 tile 导出另行统一分配、去重及 WMO doodad set ID。不可伪造坐标或占位碰撞。

raw 模型与 dir_bin 仅在 Git 忽略的 build-forever-casc/verification/models 中；原生 assembler 输出到独立 verification/vmaps，不安装。检查原生程序退出码、真实 .vmo/.vmtree/.vmtile 文件与 VMAP_4.8 magic。单实例证明 native 格式链路，不代表完整 tile 碰撞。

## 回归与未完成

Map.db2/ADT 原有证据保持。测试旧配置的 MySQL 条件路径没有被放宽；当前 native 工具构建成功与否必须记录。后续需要所有 M2 模型、全部 WMO group/BSP、实例变换、完整 vmap 与 mmap 构建以及游戏引擎真实 query。

## 实际验收

原生工具已成功构建并生成三个最终 VMAP 文件；详见[实测记录](verification/P1-NATIVE-VMAP.md)。下一步见 [P1-V4](P1-M2-TILE.md)。
