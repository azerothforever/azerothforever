# P4-A5 角色开局候选坐标的真实地形证据（2026-12-24）

## 设计与边界

当前 71619 ChrRaces/ChrClasses/CharBaseInfo 真实组合、外观及开局物品关联已验证，但没有真实 71619 服务端创建位置或合法授权。仓库原有 AzerothCore 3.3.5a playercreateinfo.sql 提供旧版本候选坐标，仅作为比较，不从公开/外部下载游戏资产，不填补 95/96 或任何现代组合缺失，也不改动原数据。不允许依据地形相符就认定真实 spawn、区域、角色授权或可以登录。

- 仅从仓库已存在的 data/sql/base/db_world/playercreateinfo.sql 解析明确 INSERT VALUES 八字段，保证字段结构、唯一 race/class、有限位置、角度、数值范围；不执行 SQL。用本地 71619 CASC 真实 CharBaseInfo 和已验证 ChrRaces/ChrClasses 目录重新提取候选组合，交集之外明确缺失/旧组合，禁止从相同 race 的其他职业或旧职业推断。
- 对交集位置按 (map, zone, x, y, z, orientation) 去重，有限最多32点；用现有 71619 map-inventory-71619-v1.tsv manifest 验证真实 WDT root 引用及 build，按 world 后端 533.33333 tileSize（worldY→tileX，worldX→tileY）计算 tile，边界必须合法。输入坐标 float32 与 native 一致。
- 调用原生 forever_casc_probe 只读本地 ADT，在旧坐标采样 actual terrain_height / areaId / hole，核对 map/tile/WDT/root 及 MCNK 256/high samples 37120；只读取实际源数据、不导出 MAPS/VMAP/MMAP、不写游戏客户端。旧 z 与地面之差绝对值、洞、不支持或缺 root 明确记录。|delta|<=1.0 仅标记为近地形候选，不是可行走、可出生或正版坐标；旧 zone 与 areaId 别误判相等（父子关系未证），明示二者数据。
- 最终输出计数与独立点比较（源于用户现有项目），不提交任何导出数据，不调用真实角色创建。失败不伪装为有效。真实客户端 trust、目标创建规则、碰撞与实际起点、未覆盖族职业仍独立验证。

验收：Python strict 解析、重复字段/坐标越界/缺候选拒绝、负坐标 tile mapping、manifest 安全索引、样本身份核对；实际本地 71619 源 ADT 只读检查、列出缺失的组合和位置差异。

## P4-A5 实测

Python 3/3；实际本地 71619 目录 56 候选组合，与旧项目 playercreateinfo 有 40 个精确 race/class 交集、16 个无旧候选（旧 race 中新增6组合，95/96共10），22 个旧组合不属于目标候选。去重后 8 点，6 个 unique Map/WDT tiles，真实 ADT 8/8 读取、root 和 256 MCNK/37120 高度证据匹配，无 hole。7 点的 |旧z-实际地形|<=1.0（35 个组合），最大近地形差0.217；race5 的 5 个组合为同一旧位置，实际 ADT 地面 138.553 vs 旧 z121.67、差16.883，未确定是否室内/地下或版本位置差异，禁止擅自抬高或视为安全出生点。旧 zone/现 area 不等价。exit0 表示比较完成，不表示创建授权。

下一步优先对近地形涉及的 target tiles 生成有界 MAPS 小批调度（已有 Map0 32,48 pilot 不重复），逐点检验源 ADT、独立 MAPS 和 native Height；碰撞/导航与真实出生点仍待独立验证。不导出完整地图、不提交生成资产。
