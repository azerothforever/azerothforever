# P5-D2 实际显示资源前缀核验

## 目标和范围
P5-D1 实际读出 4041 个唯一正 FileDataID：模型目录 1071、游戏物体 3224、交集 254。正值引用不是实际文件存在、可读或可渲染证据。本阶段只用本地 wowf/CN 71619 CASC 严格只读探针验证每个引用的文件头，将查询结果与四张独立 DB2 真实记录再次绑定。

## 设计
- 新增独立命令 `forever_casc_probe <client root> --display-asset-headers`。stdin 逐行严格十进制正 uint32（最多 10 字节），至多 8192 个且唯一；完整验证输入后才打开一次既有本地 storage，产品 build 必须 71619。复用 CASC RAII、locale 和 CASC_STRICT_DATA_CHECK，不在线获取、不零填充。
- 每个 FileDataID 只请求逻辑大小与最多 12 字节前缀，不读取完整资产，不输出原始字节。逻辑大小限制 512MiB，超限或无法确定独立分类。成功读取前缀时：MD20 需要逻辑至少 240B；MD21 需要 8 字节 envelope + 可见 MD20 tag，declared chunk >=240 且 <=logical-8；WMO 候选 REVM/MVER version chunk 长度4、version17。仅是兼容前缀，不声称 WMO root/group、完整 M2、动画、材质或渲染。其他或矛盾/截断头应保留 unknown/invalid。
- CASC 返回未找到、离线、加密不可读、其它打开/大小/读取错误分别标注，不把本地不可用误判为所有客户端中不存在。每行仅 fileDataId/status/size/prefix_bytes/error，避免复制资源。输入及输出严格上限，退出码表示完整调用而非所有文件可用。
- Python 重跑 P5-D1 四表，独立比较正引用集合、交集、每个 ID 状态一一对应和范围、成功前缀/失败条件，最终只输出聚合：唯一模型/物体/交集/总和、显示记录与角色外观/替代 creature 引用覆盖。0/负或 DB2 加密尾部不假设文件缺失；未知类型保留未知。禁止发布客户端资料。

## 验收与迁移
独立实验工具，复用既有 Terrain/WDC5 与 Python 验证，不新增 SQL、实时 handler、客户端修改或游戏状态。合成前缀、错误长度/标签/版本、重复、无效、超长、越界和截断输入；Python 结果缺失、重复、错误状态及聚合测试；CASC Release 编译、原 CTest/Python/style 回归，真实 4041 一次批量核验后记录实测差异。下一步才考虑 scope 绑定可见性候选，不猜真实 wire。

## 真实结果

2026-12-24 Win64，真实本地 4041 个唯一 FileDataID 全部得到明确状态：3914 MD21+MD20 envelope、65 WMO version17 前缀（合计 3979 已读兼容头，98.47%）、21 加密不可读、41 本地查找不到。没有 unknown/invalid 前缀。模型集合 1038 MD21、20 加密、13 未找到；物体集合 3128 MD21、65 WMO、1 加密、30 未找到；共享 254 中 252 MD21、2 未找到。不存在/加密不能当作完整文件可用。

14,213 条 readable creature display 中 14,168 关联 MD21 前缀、27 加密不可读、14 本地未找到、4 零引用；127 条 character appearance 中 125 关联实际 MD21 前缀，2 本地未找到；此前 127/127 仅指正 ID 关系存在。GO 3271：3154 MD21、65 WMO、1 加密、30 未找到、21 零引用；65 条替代 creature display 的正引用均关联 MD21 前缀。未验证完整模型、文件内容或可渲染性。

普通及 native G3D Release 编译通过，CASC CTest 2/2、native terrain 1/1、Python 81/81、C++ codestyle 通过；实际 CLI 重复/零 ID 均 exit 2。重现 `python -B tools/forever-casc/verify_display_asset_headers.py`。完整验证结果为聚合，不保存客户端文件或原始字节。
