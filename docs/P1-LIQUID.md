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
