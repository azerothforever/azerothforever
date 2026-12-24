# P1-D7a 第五图块 WMO 液体证据

## 范围、依赖与架构

面向 71619 的 Map1(30,12)，WDT 782779、root/obj0/obj1 ADT 784305/784306/784307。D2 已核实
root 111098（parent 138950、Flags=0、13 groups、451 实际 MODD）四个湿组 111107、111108、
111109、111112，其他九组为 legacy dry；root 112832 为 11 个干组。本阶段只读取 CASC，不生成 VMAP、
不改动原始数据、旧格式解析或运行时加载路径。

MLIQ 的 30 字节头、8 字节顶点记录、每格 1 字节标志已由有界解析器检查尺寸与有限高度。
新增 16 桶低四位直方图、标志高四位 OR；0xF 为无液体。旧提取器在 root Flags&4 不成立且
MOGP liquidType=15 时，以第一个湿格 nibble+1 解析 legacy ID；本实验要求全组唯一湿码，
不允许混合、全干或缺 MLIQ 时猜测。沿用仓库既有映射 (id-1)&3，0→13/14（group 0x80000），
1→14，2→19，3→20。不改变现行严格 ResolveWmoLiquidType 导出规则。

## 实施与验收

1. 有界对象清单/根组读取；严格限定实际图块、父实例、rootFlags、组列表与湿组集合。
2. 输出每个湿组的 MLIQ 维度、原标志直方图、候选 LiquidType、实际 WDC5 LiquidMaterial ID、
   Flags、LVF、SoundBank；混合/无湿码必须明确未决，不随意使用第一格。
3. 合成测试覆盖唯一湿码、高位、混合、全干、非 legacy、缺液体；不使旧导出获得新权限。
4. 编译普通与 native CASC probe，执行真实只读探测、负例、既有测试与代码风格检查。
5. 根据实际证据再设计 D7b；材质/格式无法证明时继续拒绝输出。未完成 VMAP、寻路或场景准入。

风险：现代 MLIQ 的湿码或材质记录与旧版含义不同；该实验仅证明可追溯的候选解释，不直接
认定所有现代 WMO 可按旧 VMAP 表达。所有数据均只保存在本机既有验证目录；提交只包含代码与文档。

## 实际验证（71619）

| Group FileDataID | flags | 网格 | 高度数 | 湿格码 0 | 干格码 15 | 高四位 OR |
|---:|---:|---:|---:|---:|---:|---:|
| 111107 | 14853 | 4×5 | 30 | 18 | 2 | 112 |
| 111108 | 14341 | 4×5 | 30 | 19 | 1 | 112 |
| 111109 | 14341 | 12×8 | 117 | 72 | 24 | 240 |
| 111112 | 14341 | 7×10 | 88 | 41 | 29 | 240 |

四组只有湿码 0 和干码 15，共 150 湿格、56 干格、265 顶点高度。全部由旧版
仓库已存在的 GetLiquidTypeId 规则推得候选 LiquidType 13，实际 WDC5 记录 Material=1、
Flags=1、LVF=0、SoundBank=0，与原有水面样本格式一致。全部 451 个真实 MODD 均在
保留组引用集合，探测读 951572 字节。保留所有标志（高四位 OR 不用于判断类型），无外部文件写入。

命令：

    forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 1 30 12 10311.299805 832.463013 --wmo-legacy-liquid-inventory
    python -B tools/forever-casc/verify_legacy_wmo_liquid.py

Map.db2 部分加密，已有 prefix 读取返回 3；目标 map 和实际液体 DB2 记录可读，独立校验通过。
以 Map1(39,33) 调用此模式被明确拒绝（exit 1），未输出成功标志。
普通与 native Release probe 编译、CASC CTest 2/2、Python 60/60、C++ style 均通过。
下一步 D7b 仅对这个精确根的四湿组进行材料和源证据闭合后，实验性写出原生 raw WMO；
其余九干组和第二干根仍按现行规则；第二根 set0 和 set1 并集184，不能只用 set1 的157。
预期 434 direct + 2 WMO + 181 embedded = 617 真实碰撞实例。未实际生成任何新 VMAP/MMAP。
