# P5-D6a：现代 Creature 直接显示引用证据

## 数据来源及先验限制

WoWDBDefs 公开的 [Creature 布局](https://github.com/wowdev/WoWDBDefs/blob/master/definitions/Creature.dbd)
与 [manifest](https://github.com/wowdev/WoWDBDefs/blob/master/manifest.json) 标明 1.60.1.71619：
Creature FileDataID 841631、table C9D6B6B3、layout 6E14C900、外部 ID，
四个字符串之后是分类字段，物理第 8 列（0-based）为四个 DisplayID，随后为四个权重和三件常用物品。
这里只验证名称与显示数组，不解释权重或选择概率，不使用其他客户端或网络数据。

实际本地 DB2 190 条声明记录，179 条可读、11 条位于七个加密尾区，1 copy；四元组采用 pallet array。
旧版项目的三个 display DBC SQL 基础表均没有数据，不能以旧 ID 与新 ID 数值相同推定对应，
也不得把 Creature 表当作目标版本完整 NPC 模板目录。

另一个候选源 GameObjects FileDataID 841620/table13C403A5/layout44BD453C，
实际 1526 条记录，14 列、索引列3、21位 signed packed ID；现有 reader 拒绝未验证 inline 模式。
本阶段仅对该精确身份启用现有 inline 验证并记录实际布局；关系字段/坐标语义后续另行验收。

## 实现

- 复用 WDC5 严格 section/copy/ID 边界检查；将现有两元素 pallet reader 扩展为固定大小模板，
  其压缩类型、元素数、位宽、附加数据边界和索引均严格校验。保留原两元素回归。
- Creature 逐条读四个显示 ID，原始 0 值保持，负数拒绝。独立源名称仅以有界 UTF-8 字节 hex 输出供
  本机对照，空名称显式未知，不导出图像或文件。
- 复用 P5-D3 的候选 NPC 数据，提取唯一旧 template entry 与旧 `creature_template` 名称；旧 SQL 只读且严格校验。
  比较相同 entry 的实际名称（完全一致才可作为额外线索），名称不同或语言不同保持未确认。
  将现代 Creature 的每个非零显示 ID 与已有 71619 display/model/header 目录进行逐条关联。
  数字 ID 或名称一致也不证明真实模板语义、生成、可见性；不替换 D5b 旧 display 或猜测资产。
- 输出总计、实际匹配数量和未解析原因，不将客户端记录或名称写入 Git。

## 验收

合成四元素数组、错误长度/索引、未知布局/负值/copy，保留全部原测试。
真实本地 Creature 回归、候选关联计数与 GameObjects 元数据验证，Release CASC CTest、Python、style/diff。

## 实际结果（2026-12-25，71619）

实际 Creature 179 源记录 + 1 copy = 180 条可读，全部有名称（仅本机 hex 解码）；
186 个非零显示槽关联到已验证目录，175 个 MD21 文件头、11 个加密不可读；
另 11 条 Creature 记录不可读，不能推定不存在或合成。

旧库只读验证 29947 条 creature template、196827 条 locale 记录（23953 个 zhCN entry）。
从八个实际源出生点重新抽取 274 个 NPC、86 个唯一非零模板 ID。86 个 ID **均不在 180 条可读 Creature 中**。
因此此表不能解决 D5b 的候选显示错位，未生成任何跨版本映射。
完整 GameObjects 元数据 89034B、1526/1526 可读、14 列、44 字节/行、1 section、3718 string bytes、
无 copy/加密，ID 80～706263；仅准许特定布局 signed 21-bit inline ID，关系/坐标尚未解释。

普通 Release CASC2/2、native Release terrain1/1、Python98/98、C++ style 和 Git diff 检查通过。
聚合保存 ignored `build-forever-casc/verification/modern-creature-source-71619.json`。
下一阶段验证 GameObjects 的明确图块/位置/显示来源；无可证实的匹配须继续保留未知。
