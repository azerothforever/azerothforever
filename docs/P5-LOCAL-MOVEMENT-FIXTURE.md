# P5-C2c：真实局部几何接入离线移动候选状态

## 目标

将 C2b 三个真实起点和已独立验证的 5m 导航证据，通过 C2a 的状态契约逐项实测。
仅在隔离测试程序中使用合成账号、GUID、revision 和已经测试的 54 字节观察格式，真实位置和几何来自本机 71619。
没有连接真实客户端，不声明实际游戏移动或真实持久化。

## 实现方案

- 复用 C2b collect() 重新核对实际 source/native/独立地形、完整 ground Detour 路径与静态/地形射线；
  复用 D5b WorldEntryFixture 的起点完整几何参数，严格核对 identity 和实际位置。
- C++ `--move-fixture` 仅接受完整 `--local` 起点参数（24/34 argc），stdin 一行固定 32 字段，
  不超过 511 字节且必有换行、后续 EOF；严格数值、枚举、布尔及字段数量：
  目标 XYZO 4、两端 source/native 高度/area/hole 12、两端 ground projection XYZ/distance/ground 10、
  static/ground/complete/polygon count/point count/path length 6。
- 初始化并选择合成 mover，生成固定 Time/MoveIndex=1/1 的已验证 54 字节基本观察。
  Construct LocalMovementEvidence 绑定完整保存起点、当前 experimental from、确切目标、tile 和序号；
  先测错 time、错目标及缺失路径长度拒绝且实验位置不变，再应用真实证据。
- 验证一次推进、scope 检查、旧起点实体证据失效、重复证据拒绝、下一次相同目标 stationary；
  不改变任何保存位置或向真实客户端发包。只输出固定分类与计数，真实字段留在本机子进程。
- 若任何路径不具备 C2b 完整证据，则保留未确认而不硬造数据。Python 汇总逐记录状态和独立路径计数。

## 验收

合成有效及畸形夹具（缺行/多行、错起点、非法枚举/布尔、非有限、长度异常/超界）；
三条真实几何逐条输入 C++ 并一致推进预期局部位置，拒绝错绑定/重放。Release 全量非 DB 协议、
Python 全回归、C++ style 和 Git diff。结果不是实际 71619 客户端移动权限。

## 实测（2026-12-25，71619）

重新核对 C2b 三地表图块（0/32/48、1/39/33、1/30/12）完整实际 source/native 地面、静态、
连续地形及 Detour 路径，九处代表点三方一致。实际逐条输入 native C++：
候选位置推进 **3/3**；变异证据拒绝 **9/9**（每个起点错 time、错目标、零路径长度各一）；
重放拒绝 3/3、冻结 saved scope 维持 3/3、旧起点实体 scope 失效 3/3。
三条路径末端的实验位置与观察目标一致、下一次同目标为 stationary。
仅输出聚合，未连接真实客户端或写数据库。

Release world state/entry/movement 编译通过；非数据库 CTest 27/27（新增移动 fixture vectors），
Python105/105、C++ style、Git diff 通过。聚合 ignored `build-forever-casc/verification/local-movement-fixture-71619.json`。
下一阶段扩充另两处已有可靠 MMAP 的地表图块（四条出生点记录），仍使用明确范围及独立路径证据。
