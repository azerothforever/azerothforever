# P1-B5 多层液体无损候选格式（MLQ2 v1）

## 目标和边界

基于 P1-B4 的真实 ADT 证据，保留每一层 LVF0 液体的已验证语义，不将重叠或异类型区域压平。仅构建本地验证侧车，不修改 MAPS v9 格式，不加载到生产世界，不发布客户端衍生数据。旧 MAPS 导出仍拒绝多层。只有实际读取并验证的 source layer 才可写入，未知格式、遗留 MCLQ、越界或非有限数值直接失败。

## 二进制合同

小端，不使用 C++ 结构体内存布局。文件头 32 bytes：ASCII MLQ2、u32 version=1、u32 client build=71619、u32 mapId、u16 tileX、u16 tileY、u32 WDT FileDataID、u32 root ADT FileDataID、u32 layerCount。坐标 0..63，两个 FileDataID 非零，层数最多 16384。

每层固定 60 bytes：u16 cell (0..255)、u16 source layer index (0..63)、u16 liquid type、u16 raw format、u32 effective format (=0)、u32 sound bank、u8 x/y/width/height、f32 min/max、u64 coverage（cell 8×8 局部方格，bit=y*8+x）、u8 属性存在标志、3 bytes 保留零、u64 fishable、u64 deep、u32 vertexCount。随后 vertexCount 个 f32 高度和 vertexCount 个 u8 depth，源 row-major，包含未湿润的顶点。高度有效且 min<=max；矩形在 8×8 内，coverage 不得落在矩形之外。vertexCount=(width+1)*(height+1)。属性按 source cell 原样留存，缺失时 flag=0 且两值为零。按 cell 和连续 source index 递增，无重复。最大约 8 MiB；输出仅指定 .mliq2 文件，不覆盖。空液体、未解析格式、旧式液体不得伪造。

## 验证计划

- C++ 解析和序列化测试覆盖同类型重叠、不同类型不重叠、空 bitmap、属性、未知 format、截断和不合法 identity；独立 Python 逐字段检验长度、排序、类型、覆盖、属性与计数。
- 本地实测 Map1(30,12) 15 层、1215 样本、354 wet squares、93 重叠方格；Map1(39,33) 114 层、9234 样本、5592 wet squares、同 cell 异类型 1；单层 pilot Map0(32,48) 43 层及 3483 样本。
- 原生 terrain 测试保持通过。此阶段仅完成候选数据表达；后续另行设计 layer-aware 查询和碰撞/地表判定，禁止对客户端实际联机作未经证实的承诺。

## P1-B5 实测结果

| 样本 | 字节 | 层 | 各高度及 depth | wet squares | 重叠 squares | 同 cell 异类型 |
|---|---:|---:|---:|---:|---:|---:|
| Map1(30,12) | 7007 | 15 | 1215 | 354 | 93 | 0 |
| Map1(39,33) | 53042 | 114 | 9234 | 5592 | 0 | 1 |
| Map0(32,48) | 20027 | 43 | 3483 | 1180 | 0 | 0 |

三个样本全部保留原始 cell 属性、每层矩形与全量顶点，独立 Python 字段及计数验证与 source 诊断一致。C++ 回归 2/2，独立 Python 3/3；禁止原 MAPS 多层压平规则不变。Map DB2 仍有 6 条加密不可读记录，探针按约定返回 3；不宣称完整客户端支持。生成物仍在本地忽略目录，不提交。下一阶段需要独立 layer-aware 查询测试和与地形高度的联合判断。
