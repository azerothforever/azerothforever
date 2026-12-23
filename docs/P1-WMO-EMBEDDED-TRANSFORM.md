# P1-V7C：WMO 内嵌 M2 实例原生变换与装配

## 目标及范围

P1-V7B 已核验 6,430 个实际选中内嵌实例，共 328 种 M2、4,007 个有碰撞。先选择实际 WMO 107202（MODF UniqueId 10228，set 0，2 个有碰撞的 MODD 定义引用同一种 M2），实现真实父实例变换、子四元数/比例、隔离唯一 ID 和原生装配。不把父 WMO 的其余几何、全局世界 ID 及复杂 WMO 完整碰撞纳入本次样本验收。

## 复用项目原生数学实现

不另造四元数/Euler 库。根 CMake 增加 `FOREVER_CASC_TOOLS`（默认 OFF）可选构建 modern CASC 工具；当根项目存在 `g3dlib` 时，链接现有 G3D 实现并开启 `FOREVER_NATIVE_G3D` 编译条件。独立 probe 现有功能保持可独立编译，只有 root-native 构建开启 `--wmo-embedded-output`。复用已下载的 pinned CascLib 源在 `build-forever-casc/_deps/casclib-src`，不重新下载；不改变默认 server/工具配置。

- 参照当前 `src/tools/vmap4_extractor/model.cpp`，父位置 `(z,x,y)`、父矩阵 `fromEulerAnglesZYX(rot.y,rot.x,rot.z)`，子局部位置乘父矩阵再加父位置（本阶段严格限制父比例=1）。子矩阵 `G3D::Quat(x,y,z,w).toRotationMatrix() * parentMatrix`，以本项目旧 extractor 的 `toEulerAnglesXYZ(z,x,y)` 输出角度；子比例保留 float，不量化为 MDDF 整数。
- 用 P1-V7B 的选择机制读取真实 parent、MODS/MODD/MODI/MODR，按实际索引顺序稳定选择；本测试限定两条已证实碰撞实例，无未知 flags 和无全局 WMO。若父非单位比例则拒绝，不应用未经验证的变换。
- 当前原生 dir_bin M2 实例格式无 bounds，使用已验证 `MOD_M2=1`，保留浮点变换。隔离验证 ID 从 0x80000000+实际 MODD index 分配，并核验不与该 tile 全部真实 MDDF/MODF ID 同名；只用于此单一父 WMO 样本，不作为最终全地图 ID 规范。随后全量阶段需跨 tile 注册 `(parent UniqueId, MODD index)` 唯一映射。
- 目标必须为新空 `build-forever-casc/verification/wmo-embedded` 子目录，生成一个唯一 raw 模型与两条 M2 dir_bin；原 core WMO/其它实例明确未合并。

## 验收

1. 根 map-only 配置仍不需要 MySQL；CascLib 与既有原生工具链接成功。独立 CTest 2/2 不回归；native 配置 CTest 2/2 增加实际 G3D 变换测试：身份、旋转 90°、子比例及非法父比例。
2. 本地真实 root 107202 对应两条 selected collision definitions 转换；打印源/目标 ID、坐标、旋转、比例，核验原始引用、有限变换、两者不同 ID、独立原生文件读回与 bounds。
3. 用现有 `vmap4_assembler.exe` 及 `verify_vmap_tile.py` 核验实际内嵌 M2；结果明确不含 WMO 父几何，后续再整合 parent 和完整 tile，完善 ID registry 与 runtime query。

参考项目自身旧 `Doodad::ExtractSet` 与用户指定 [ForeverCore model.cpp](https://github.com/Karrz1/ForeverCore/blob/719197e82751d95831b72f6cc01f2d2ee14f907c/src/tools/vmap4_extractor/model.cpp)。

## 真实验收

根项目原生 G3D 构建、独立构建均通过。107202 的 2 个实际内嵌实例已转换并原生装配，详见[实测记录](verification/P1-WMO-EMBEDDED-TRANSFORM.md)。
