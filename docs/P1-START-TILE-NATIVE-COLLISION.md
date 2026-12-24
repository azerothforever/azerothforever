# P1-C5 第二图块原生 VMAP/MMAP 及精确开局点核验

## 目标与依赖

P1-C4 已严格读回 Map1(32,37) 本地 raw 315 instances、88 models、9145 唯一三角形、192416 bytes，未补造缺失声明。已有 native MAPS 0013732.map 和独立 source/native point verification。本阶段使用原生 assembler / mmaps_generator 生成这张图块新的本地验证资产，验证精确开局候选点（原 legacy race6 关联位置 -2917.580078125,-257.9800109863281,52.99679946899414）。不移动角色、不启动生产 worldserver，不把局部地面/线段 LoS 当作正式入场权限。

## 数据身份与 bounded 运行

- 先重核 raw verification 与源计数、注册表、全部 mesh，dir_bin SHA256 e827198ff495efb243a2318a18e10513f103b54a88cf26ba5288c2fd295e00c9，registry SHA256 b9639d8227c6a0f28894503f2dddfead89e1be76fe22cf9de613deb9f5bb022a，模型和文件数精确核对。MAPS 0013732.map 读取 start-maps-1-32-37 的已验证 batch record，SHA256 和 map/tile/manifest 检查；无完整源即不生成。
- 新建固定 ignored root（start-collision-1-32-37-native），内部 maps/vmaps/mmaps 必须全新且空，copy 单个已验证 MAPS；vmap4_assembler 以精确 raw dir 为源和新的 vmaps dir 为目标，生成 001.vmtree、001_32_37.vmtile 及88模型。独立 verify_vmap_mixed.verify 严格对照315实例、局部 transforms、bounds、树引用、88原生 model bytes 与全部 raw groups/triangles。输出文件集合与模型数量相符，超额拒绝。只使用本地，禁止提交衍生资产。
- 在该 root 运行已编译 native mmaps_generator 1 --tile 32,37 --threads 2 --silent，只使用单一 MAPS+VMAP，输出预期 001.mmap 与0013732.mmtile；邻接图块缺失明确局部证据。记录二文件长度及 SHA256 和原生成功日志。本地配置 DataDir="."，不连接真实数据库；源和产物预算分别<=64/128MiB、至少1GiB C盘空余，单目标 bounded。若 generator 输出/文件不符，不声称成功。
- 复用 runtime_probe CheckEntryPoint，显式增加 fixed --entry-point-1-32-37，map1 tile32,37、原生 grid37,32、期待315实例、只接受对应有限点，不允许任意地图选择；保留原 pilot --entry-point 回归。输出 native MAPS height/area、VMAP 10m bounded static ray hit/no-hit、竖直 LoS、Detour NAV_GROUND nearest/dist，与该 source ADT/native MAPS exact point 双校验。源位置须来自现有 verify_start_candidates.py 真实候选，独立 Python 验证 map/tile/point/height/distance 和证据不足分类；无最近地面或其他证据缺失明确 report，不伪造成功。
- 所有输出只在 ignored verification 子目录，保持 source map/raw 不变；不得删除旧 pilot 或失败输出。非空目录、越界坐标、非有限坐标及错误 map/asset identity 拒绝；只提交工具、测试、聚合结果和开发文档。

## 验收

Map1(32,37) 315实例/88模型全部原生对账，局部 MMAP 两文件由原生生成并能加载；精确旧开局点得到真实静态与 ground projection 数据，原 map0 pilot 保持完整回归。记录其他6个缺完整资产开局点，不代表全图可玩。CASC C++/Python、候选 entry 专项、C++ style。
