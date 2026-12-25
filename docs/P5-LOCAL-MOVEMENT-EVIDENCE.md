# P5-C2a：局部实验移动状态及证据契约

## 目标

在 C1 严格观察及已验证八个出生点的基础上，建立离线候选位置推进。
既有保存位置/账号/GUID/revision 完全冻结，不授权实际游戏移动，不持久化、广播或修改生产 handler。
仅增加实验位置与最新待证据观察的绑定，为下一阶段真实 source/native 几何适配做准备。

## 状态设计

- Initialize 后实验位置等于保存位置，仍须先 SelectMover。Observe 继续原有严格 codec、scope/GUID、
  WDT、time/index 双递增验证。最新有效观察取代旧 pending；与当前实验位置一致则视为 stationary，
  并清除 pending。非法或重复观察不改变 pending 或实验位置。
- ApplyLocalMovement 仅接受现有绑定 scope/revision、71619、完整冻结 saved origin、图块身份、当前实验起点、
  确切观察目标 XYZO、Time/MoveIndex。调用方必须独立生成证据，非客户端字段。最新有效观察之前的证据拒绝。
- 本阶段只接收已测试的 basic fixture flags 子集（0x80000001 mask）、无 fall、pitch=0，方向/速度/重力不推断；
  同一 WDT 图块，实验距离水平 >0 且 <=5m，垂直 <=2m，起终点 Z 有限且绝对值 <=20000m。
  纯转向、地下 WMO 支撑、泳/飞/掉落及跨图块等不进入此初始地表契约。
- 两端 source/native 地表证据必须各绑定精确坐标和 tile/WDT/root/build/map，非 hole、area 一致、
  高度有限且差小于 0.05m，位置距源地面 <=1m。两端独立 Detour ground projection <=2m、
  数值有限且距离复算一致；静态射线 clear、连续地形射线 above、完整 path（1..256 polygon、
  2..256 straight points，长度有限、至少投影间直线距离且 <=10m）。仅为保守局部直行实验，不解释真实碰撞半径。
- 证据不通过时不改变位置及 pending；通过才一次性消耗 pending、推进独立实验位置。
  保存位置、revision、网络、SQL 均不改。首次推进后，旧起点的实体候选 scope 永久失效（即使回到原坐标），
  需要新的实验实体证据方案，不能复用旧射线。返回值明确是 candidate 而非授权。

## 验收

合成成功推进、回程、重复、旧序号/新 stationary 使旧 pending 无效、scope/GUID/tile/build/revision、
非有限、hole、超界、缺证据、错误投影、partial/blocked/unknown、原保存位置不变及实体批次失效。
运行原入场、观察、实体和非数据库协议回归、Python、C++ style/diff。
真实本机几何下一细段用已验证 pilot 与现代地图的小范围导航路径适配；在真实复核完成前不声称实际移动可行。

## 验证（2026-12-25）

Win64 Release world state/entry/movement 目标编译通过；非 DB 协议 CTest 26/26（20.38s），
Python102/102、C++ style、Git diff 通过。
合成 5m 水平候选推进、返回起点、一次性消费与 stationary 覆盖旧 pending，严格验证 2m 垂直界、
错 scope/revision/目标/起点/时间/索引/图块，拒绝 fall/未支持 flags、路径不完整/长度异常/静态或地形受阻、
投影和源/native 高度不符；无实际持久化，旧实体候选 scope 永久失效。
这是状态契约合成验收，不宣称 71619 实际客户端移动已验证。
下一阶段 C2b：从已有真实地面局部 5m Detour path 取两端投影、完整直线路径长度、连续地形和静态射线证据，
将实际几何与合成观察经严格离线 fixture 送入 C++ 状态，验证能否推进以及明确拒绝原因。
