# P5-C2b：实际有限局部导航路径验证

## 目标和范围

为 C2a 独立实验移动位置提供真实本机几何证据。只接受三个已有实际 ground MMAP 的地表图块：
Map0/32/48（pilot）、Map1/39/33 和 Map1/30/12（MTR2）。地下 WMO 目前仍不进入地表契约。
不建立全图导航、不猜测客户端移动协议、新的行走速度或碰撞半径。

## 方案

- native runtime probe 新增严格 `--local-move-path map tx ty wdt root sx sy sz ex ey ez`。
  核对 exact 图块/版本身份、有限起终坐标、同图块 0<水平<=5m、垂直<=2m、Z绝对值<=20000。
  固定已验证本地目录，无用户任意路径；严格两 MMAP 文件、配置目录、本地大小与目录安全检查。
- 使用已有 MMapMgr/Detour，加载唯一 tile，ground-only filter；要求两端投影 <=2m、投影仍在 tile，
  路径非 partial/超限/offmesh，polygon chain 与直线终点一致。输出固定身份/坐标、两端投影及距离、
  完整 straight 数组及长度（1..256 polygons，2..256 points，长度<=10m）。
  找不到符合约束的路径明确输出不可用，不将失败等同真实禁止。
- Python 复用既有实际 source/native/独立四三角地形、静态 VMAP/连续 terrain ray 验证。
  优先起点 +4,+3；若高度超界、洞或其他证据失败保留状态，不制造成功；Python 独立复算直线长度及
  投影距离、严格解析身份/数量/顺序及原始限定条件。复核 MMAP/VMAP/地形散列不变。
- 原程序与生产 handler 不改；不访问真实 DB、客户端修改或真实游戏运动；
  用户本机子进程传递数字，最终仅聚合分类。C2c 才把完整真实证据与合成观察送入 C2a C++ 状态。

## 验收

真实三个地表点局部查询，正确区分可用、不可用和证据不匹配；合成 parser 与非有限、小于/超出边界、
错误图块身份、方向/长度、截断/附加记录拒绝。普通/native Release、Python/CTest、style/diff 通过。

## 实测（2026-12-25，71619）

真实八起点/六验证图块均复核；仅选三个地表路径候选，水平 +4,+3m，终点 Z 来自真实地形独立插值。
每个起终点及中点 3 处 source/native/独立地表一致（合计 9 处），静态射线 clear、连续地形射线 above。
三条完整 ground Detour 路径，均 1 polygon / 2 straight points，投影距离和路径长度独立复算一致：

| 图块 | 起点投影距离m | 终点投影距离m | 路径长度m |
| --- | ---: | ---: | ---: |
| 0/32/48 | 0.247612 | 0.352104 | 5.001633 |
| 1/39/33 | 0.198730 | 0.123318 | 5.000707 |
| 1/30/12 | 0.727661 | 0.497925 | 5.006743 |

全部 3/3 ready_for_state_fixture。对错误 root、NaN、水平越界、垂直越界、跨 tile 五个 native 请求均拒绝。
普通 CASC 2/2、native runtime Release 及 terrain CTest 1/1、协议26/26（新增 fall section 拒绝验证）、
Python104/104、C++ style/diff 通过。只在 ignored `build-forever-casc/verification/local-navigation-path-71619.json` 保存聚合。
本阶段没有将实际路径输入候选状态；C2c 使用 collect() 重新验证完整证据并通过合成观察进入 C++ ApplyLocalMovement。
