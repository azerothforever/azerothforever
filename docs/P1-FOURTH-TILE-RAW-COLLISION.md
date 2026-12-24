# P1-D4 第四真实图块闭合碰撞导出（共享 WMO 模型）

## 目标与边界

Map1(39,33) 已有 MTR2 保留全部 114 液层与 2 个高分辨率洞位。静态物体预检 24 个 group 均为 dry，9 root 实际引用闭合，但 110985 头部声明比实际 MODD 多 12。仅容许这个确切缺口，不重建不存在的定义，不改变原 plan 的 blocked1。另一个差异是 107915 独立共享模型的三个真实 WMO placement，不能删掉任一实例；应只序列化模型一次。

精确目标：build71619，map1/tile39,33，WDT782779，root ADT786440，obj0/1=786441/786442。574 direct/159 models 中 425 有碰撞；11 WMO placements / 9 roots、24 dry retained groups、129 selected embedded/108 有碰撞，201 source model union（含空）。期望 425+11+108=544 实例。

| Parent | Root | group FileDataID | declared/actual | MODS (start,count) | set/selected/collision | BSP |
|---|---|---|---|---|---|---:|
|175999|110985|110986–110992|38/26|(0,26)|0/26/22|9636|
|254174|107917|107918,107919|3/3|(0,3)|0/3/3|1350|
|255168|111526|111527–111532|0/0|(0,0)|0/0/0|6219|
|274287|112816|112817–112819|18/18|(0,0),(0,18)|1/18/15|3912|
|350509|113100|113101,113102|114/114|(0,0),(0,41),(41,38),(79,35)|1/41/31|2039|
|451823|107922|107923|37/37|(0,0),(0,37)|1/37/37|228|
|451824,451825,451835|107915|107916|0/0|(0,0)|0/0/0|28|
|71542185|113200|113201|4/4|(0,4)|0/4/0|1302|
|71542195|108183|108184|0/0|(0,0)|0/0/0|382|

全部 parent flags12/scale1024，child flags0。110985 及107915 的 type15 为 legacy dry 标记（实际 has_liquid=0）。

## 实施与验证

- 复用 ExportDryCollisionTile 的精确身份限制与 source/output 额度；新固定 11 parent 表，保留原第二/第三图块行为。非精确 tuple 不获允许，实际定义、组、set、引用闭合及选择 indices、flags/collision counts 严格核对。
- 共享 root107915 仅对第四图块精确三 parent 允许复用已验证空嵌入模型；唯一 root 的 source/group 统计只核算一次，保留三个独立 WMO placement 与原 unique ID；禁止其他重复 root/instance。模型文件不重复写入，验证已 stage 的同 root artifact，严禁与 M2 ID 冲突。
- 输出仅新空的 ignored verification 直接子目录 start-collision-1-39-33-raw；source 512MiB/单文件128MiB、输出64MiB、reserve1GiB；先完成全量验证再写。独立 Python manifest/source plan/closure、registry/dir_bin、raw model/BSP 计数，校验共享 model 对应所有 placement，保留原订正条件。第二/第三默认验证不变。
- 普通/native G3D Release，CASC C++/Python tests、style；实际导出读回，错误目录/已存在/错误身份/非 G3D 拒绝。原 MTR2/旧另图块 hashes 不变。不提交游戏资产、不要生成假旧 MAPS。下一步仅 VMAP 装配和 MTR2+VMAP 真实局部点证据，MMAP 另需现代液层保真设计。

## 验收

544 真实碰撞 placement、唯一 WMO 9 模型（共享模型3实例）；准确 tri/bytes/hash 以实测记录。原12缺失 MODD 不补造、不解除原 plan 拒绝，不代表现代客户端入场成功。

## P1-D4a 真实导出结果

第四固定图块 544 实例（425 direct+11 WMO+108 embedded），162 个 unique collision model（153 M2+9 WMO），32825 unique model triangles，611793 bytes，source4325962 bytes。root107915 的 451825/451835 复用已严格验证的 451824 原模型；三个 placement 全部保留，24 group/9 root 仅核算一次。root110985 实际 26/声明38，缺12不补造；原只读 collision plan blocked1 未修改。

| 文件 | SHA256 |
|---|---|
| dir_bin | e72c25f201c417054cb1a7965ad5532112091c8ec279d68f3d3943b7e96e37ed |
| registry.json | 5f4cf62a2543cabdd14d771e9184722797759a5fd4ab9a8744c194d9df187069 |

独立 Python verifier `--fourth-tile` 真实 source/closure/registry/model/dir_bin 全部核对，旧第二和第三图块继续验证原 hash 不变，MTR2 hash 不变。普通/native G3D Release、CASC2/2、Python52/52；原 DB2 partial metadata/退出3 仍保留，仅以明确导出成功且独立读回确认。新文件均忽略，不提交。下一步第四 native VMAP 与 MTR2 精确局部查询，不生成降级 MAPS/MMAP。
