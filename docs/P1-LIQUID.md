# P1-M2：现代地形液体、洞穴与 maps 产物

## 目标与限制

上一阶段已验证实际 Azeroth tile (32,48) 的 ADT 根文件 778027、37,120 高度采样和北郡山谷出生点高度。下一步先核验该 tile 的水域与洞穴数据格式，避免把有水或高精度洞穴的地形错误输出为完整可加载 maps 数据。

参考 [现代 ADT 液体结构](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/map_extractor/adt.h)，现有地图输出/输入定义 [GridTerrainData.h](../src/server/game/Grids/GridTerrainData.h)（MAPS version 9）与 [旧提取器](../src/tools/map_extractor/System.cpp)。现有核心 holes 使用每 cell 16 位低精度位图，现代 64 位高精度 hole 不能无条件转成低精度；出现不可无损映射的洞穴时暂不导出旧格式。

## 首个可验证切片

1. 扩展已有 ADT 读取：每个 MCNK 读取 area ID、旧液体标记、低精度 hole / 高精度 hole 标记。区分实际存在洞穴的 cell 与只有标志但为空的 cell。
2. MH2O 作为顶层区块，256 项 header（每项 12 字节；instances offset、layer count、attributes offset）。各层描述 24 字节：LiquidType、LiquidVertexFormat、最小/最大高度、x/y/width/height、存在 bitmap 偏移、顶点偏移。
3. 校验 chunk、偏移、数量、引用边界、液体矩形范围以及有限高度。先报告非空水域 cell、layer 数、液体 ID/vertex format 与高度区间。对于 LiquidObject 关联格式及当前未验证的顶点格式，不猜测高度/深度语义。
4. 从实际液体目录验证观察到的 LiquidType 和 MaterialID。后续按实际出现的顶点格式处理高度、存在网格及 deep 标志。
5. 核心兼容的地图产物在验证 V9/V8、area、holes、liquid 所需数据后才生成。允许隔离的仅地形实验产物，但显式后缀/目录区分，不安装到服务端 DataDir、不标为完整地图、不把水域当干地。禁止导入完整客户端资产到 Git。

## 验收

- synthetic MH2O 有效层、非法偏移、截断和高精度洞穴 fixture 验证。
- 真实目标 ADT 输出各类 hole、legacy MCLQ、MH2O layers 与 formats。若存在液体，明确进入对应 format 的粒度验证，不宣称地图可安全进入游戏。
- 真实数据首次可复验后，补充实际格式/ID，确定地图输出下一个有界实现工作。
## 实测 71619 水域证据与类型解析

Azeroth (32,48) root ADT 778027：43 个液体 cell/43 层，原始类型 1240、1288；原始 vertex format 字段为 20335、20340（>=42，为现代间接引用），液面声明范围 70.201–143.96；2 个实际非空高精度 hole cell，无低精度 hole 或旧 MCLQ 液体。

下一步从真实 LiquidType 表得到 SoundBank、MaterialID，再从 LiquidMaterial（包括 copy 表）取得 LVF，按[参考实际顶点格式路由](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/map_extractor/System.cpp) 解析 >41 的间接引用：若 LiquidType=2 则 Depth，否则依据材质 LVF。输出实际类型、材质、格式和原始间接 ID。未匹配 schema/ID 时失败；不将原始 20335/20340 当成顶点格式或擅自猜测。高精度 holes 需要另行验证是否能够无损转低精度，当前暂不生成 MAPS 文件。
### 已验证的液体目录路由

类型 1240 / 原始引用 20335，以及类型 1288 / 原始引用 20340，均实际解析到 LiquidMaterial ID 130（copy of 1），SoundBank 0，LVF 0（HeightDepth）。据此只实现本次观测到的 LVF0 顶点结构：每层 (width+1)×(height+1) 个 little-endian float 高度，随后同数目的 1-byte 深度数据；存在位图使用 width×height 个 bit。读取完整有界区间，统计实际顶点范围并校验有限值，不解释未证实的深度单位。无 vertex 数据或未知 LVF 时明确拒绝完整顶点验收。

对高精度洞穴的每个 2×2 小格检查四位是否全同；若混合则旧版 16-bit coarse hole 无法无损表示，应阻止生成可投入运行的旧 MAPS 文件。

## 首个隔离地图产物规格（实测后）

已验证：43 层 LVF0，3,483 个实际高度点与 3,483 深度字节，1,180 个存在方格；两个食洞 cell 的高精度位图均可无损压成旧版 4×4 holes（混合格为 0）。因此可为当前 tile 生成隔离的 MAPS v9 格式产物：

- 由 256 cell 按 y/x 顺序构建 16×16 area/holes、129×129 V9、128×128 V8 浮点高度。
- 共享 V9 边界若高度相差超过 0.01，拒绝导出并记录；不依赖无证据的填充值。area ID 超过 uint16 拒绝。
- 当前仅导出已核验的 0 类 SoundBank（水）。每 cell 仅一层液体，保存真实 liquid entry、flags=water；不把未实现的多层或非水类型默默覆盖。用存在 bitmap 填充可见方格左上高度，干格使用旧地图约定的 -500 哨兵值；完整 129×129 浮点液体矩形。
- 若发现 MFBO，校验并保存原 9 max+9 min int16 flight bounds；非零旧 MCLQ 或不可压缩洞穴拒绝。
- 按 GridTerrainData.h 44 字节 header、MAPS magic、version=9、build=71619、AREA/MHGT/MLIQ/holes 偏移与大小写出；显式 little-endian 编码，不写未初始化内存。
- 仅允许写入用户指定的、尚不存在的本地 build-forever-casc/verification 目录路径。保留文件于 gitignore，不安装运行环境、不推送数据资产。
- Python 独立读回校验文件 magic、偏移、区段长度、area/liquid/holes、主地形插值与真实原始 ADT 一致。此为旧 MAPS **格式**产物，尚未启动核心真实加载；现代 LiquidType DB2 尚未接入旧 DBC 运行时，未完成 WMO/M2 碰撞与寻路，不能用于对外运行。

验收：选定 tile 写出 0004832.map，独立读回出生点高度约 83.5309、AreaID 9、hole=false；水域 1180 方格及真实类型 1240/1288、洞穴数据在产物中保留。测试 fixture 覆盖位置越界、共享高度差异和非法输出条件。

已生成隔离的真实格式产物并通过独立读回核验，详见 [P1-M2 验证记录](verification/P1-LIQUID-MAPS.md)。
