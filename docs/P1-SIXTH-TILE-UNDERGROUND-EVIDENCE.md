# P1-D8a 第六图块低于地表的出生候选证据

## 问题与范围

仅 build71619 Map0(28,28) WDT775971/ADT777127/777128/777129。race5 原 playercreateinfo
非 DK 五行 map0/zone85/XYZ(1676.71,1678.31,121.67)，float32 保存位置
(1676.7099609375,1678.31005859375,121.66999816894531)。实际现代地表 138.553、area154、
hole=false，差16.883m。不能直接改 Z：可能为地下 WMO，但尚未证明。

## 实施与依赖

- 重读源 ADT、对象清单及 collision-plan；实测 642 direct/370 collision、5 WMO/27组全部干，
  598实际定义；root106695 宣称138、实际118，少20，保留组引用均覆盖118，父140627选中set0为空。
  其余根无 shortfall。当前计划仍 blocked parent1，不能宣称全部原生 VMAP。
- 新只读精确 --wmo-candidate-bounds 模式，读取源 MODF placement 的位置、rotation、scale、
  lower/upper、flags/set、各 MOGP 原局部 lower/upper（有限、顺序检查）及碰撞计数；
  有界 CollisionPlanBudget，输出证据，不写 artifact，也不扩大已有导出许可。
- 独立 Python 用已存在 SerializeSingleWmoPlacement 轴顺序(2,0,1)，
  VMapMgr2 internal(mid-x,mid-y,z)、ModelInstance inverse Euler ZYX(yaw=rotY,pitch=rotX,roll=rotZ)
  和 unit scale，判断候选落在哪些父 AABB 和局部 group AABB。另核验地表高度差及 SQL 保存坐标。
  AABB 仅候选粗筛，不证明地下 floor、group membership、LoS 或寻路。
- 普通/native 编译，CASC CTest、Python、style、旧模块回归；未知图块拒绝。后续若候选落在实际
  WMO 范围内，使用精确源根原生 VMAP 真实低处射线再判断，不能凭 AABB 确定坐标。
  对 106695 shortfall 不补造源文件，是否可导出需单独核实实际定义/set/ref 全闭合。

## 验收和风险

实际父、组、范围与原 plan 对照完整；局部变换和范围包含通过合成测试；真实结果说明 AABB
支持或反驳地下假设。必须维持 mismatch、未授予入场，不生成旧 MAPS/MMAP，不更改数据库或客户端。

## 实际结果

真实保存点 VMAP internal(15389.9560546875,15388.35546875,121.66999816894531)；
五父全量及27组读取1874150 bytes。仅 parent85944/root110650（逻辑 rootID712、Flags5）AABB
包含此点，父坐标(15408.083008,15403.750977,141.233994)、yaw0.5°、scale1，
范围 lower(15386.356445,15369.106445,120.502403) upper(15428.130859,15412.810547,158.506531)。
反变换局部点(-18.260612543,-15.236736535,-19.563995831)，仅组110655/逻辑group1490包含，
局部AABB lower(-21.650108,-34.456882,-20.731590) upper(5.754294,4.078782,-7.299161)，
flags10757/flags2=0，2650 vertices/3034 BSP triangles，无液体。其他四父及其22组均不包含。
这一结果支持“地下 WMO”的候选解释，不证明脚下真实碰撞面或可移动。

| 父 / 根 | 声明 / 实际 | MODS 源区间 | 选中 / 碰撞 |
|---|---|---|---|
| 85944 / 110650 | 179 / 179 | (0,108),(108,67),(175,4) | 108 /17 |
| 97833 / 106800 | 85 /85 | (0,3),(3,16),(19,17),(36,49) | 19 /6 |
| 140627 / 106695 | 138 /118 | (0,0),(0,30),(30,34),(64,54) | 0 /0 |
| 70052623 / 111551 | 91 /91 | (0,91) | 91 /57 |
| 70052625 / 106803 | 105 /105 | (0,11),(11,47),(58,47) | 58 /24 |

全部实际 MODD 与 set 并集、保留组引用均闭合，只有 root106695 缺20且已选 set0 为空，
保留 plan blocked parent1，不补造源定义。源 plan 2705782 bytes，370 direct collision/642，
104 embed collision/276 selected，模型并集102。后续精确完整 raw 预计479实例 = 370+5+104；
检查根/组及 set0 与选中集并集，特别是 empty set0 和缺20的根。需要原生 VMAP 下向射线证明
实际 floor，再讨论地下候选校验，不以地表比较强行抬高 Z。

    forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 0 28 28 1676.709961 1678.310059 --wmo-candidate-bounds
    python -B tools/forever-casc/verify_sixth_wmo_bounds.py

普通/native Release、CASC2/2、Python67/67、style通过；错误第五图块调用拒绝 exit1。
第五湿 raw 617实例及原哈希回归通过。未导出第六图块，不改 SQL 坐标，不授权入场。
