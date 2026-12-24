# P1-D8d 第六真实干地形 MTR2

## 范围与依赖

仅71619 Map0(28,28) WDT775971/root777127/objects777128/777129，源 ADT454788 bytes、
256 MCNK/37120 heights、3非零 high-resolution hole cell、0 lowResHole、0 highResUnrepresentable、
0 legacyLiquid/0 MH2O cells/0 liquid layers。地表源138.553 area154 hole=false；
已验证地下原生 floor121.670418/ceiling128.306152（父85944/root712/group1490）。
本阶段只是保存真实地表 mesh，不把地表用于地下候选高度 gate、不更改保存点。

## 设计

现行 MTR2 version1 包含40字节头、256×596字节 MCNK cell、可选36字节 MFBO、嵌入 MLQ2。
已验证两个湿图块必须保留非空 MLQ2，独立 MLQ2 仍拒绝空 payload。
新增显式液体长度0仅许可 71619/map0/28/28/WDT775971/root777127 精确干身份，
无 MLQ2 区段；不造虚构水层、不接受湿图块截断/清零后冒充干图块。
无液体身份必须与实际源类型、legacy/MH2O 计数、原始孔信息核实；其它格式边界不变。

CLI --modern-terrain-output 只允许精确新文件 build-forever-casc/verification/modern-0-28-28.mterrain，
严格WDT/root/objects、实际454788 bytes、256/37120、3个高分辨率孔、0液层，
ReadAdtTerrain 现代模式保留全部源高度/area/孔/flight。字节 roundtrip、实际样本、1GiB reserve，
拒绝覆盖/错误图块/假空MLQ2；原已验证两个湿文件不变。

## 验收

- C++ 与独立 Python 严格解析、干 MTR2 exact identity、全部高度和4面/格 Recast mesh 指纹，
  原始孔位的真实 ADT 与C++/Python样本比对，不生成缺失/降级 MAPS/MMAP。
- 实际保存点地表及至少3个真实 highres hole cell 的孔格样本，全部0液层，
  同时保留已验证地下原生 floor 作为区分；下一阶段才能尝试地下 Detour。
- 合成测试 dry roundtrip、错误 identity、截断湿 payload、干带假液体/独立 MLQ2 空拒绝。
  普通/native Release、CASC CTest、Python、style、原湿 MTR2/mesh 和地下 native 回归。
- 只提交代码和开发文档，不提交客户端原始或导出资产，不授权入场或真实登录。

风险：表面与地下 WMO 在同一 XY 有多个高度，后续必须用 VMap 地下实际 floor 而不是直接
使用 surface；无液体现代 mesh 的 Detour header usesLiquid 需按实际生成结果验证。

## 实际结果

第六 MTR2 实际生成152616B（40 +596×256，flightBytes=0/liquidBytes=0），
SHA256 08ab5d581aac6314a202502e7edf6de1cedb8d8d5057278b1225ac1d0a31b562。
源 ADT454788B，256 MCNK/37120高度全部保留。不生成空 .mliq2；已验证源没有 legacy/MH2O 液体。
最初真实 dry 收集暴露旧 ReadAdtTerrain 对任何 layers destination 强制非空，现仅现代
容器收集器允许真实零层且严格校验实际计数，独立 layers destination 仍拒绝空。

| highres cell | 掩码 | 实际孔格数 |
|---:|---:|---:|
|40|211934100062208|8|
|41|217020518514229248|12|
|238|50528256|4|

24个真实孔格，地面37120 vertices/65440 triangles，0液面顶点/三角面，
独立 Recast-frame mesh FNV64=11822410543714083285，native C++ 字节/索引/指纹完全一致。
三个实际孔格的源 ADT probe 与 C++/Python 查询均 hole=true 且0液层。
保存候选 XY 表面138.5533905 area154 hole=false；地下真实原生 floor121.670418、
ceiling128.306152、headroom6.63573456、LoS clear 复验通过，切勿将表面当成脚下 ground。

    forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 0 28 28 1676.7099609375 1678.31005859375 --modern-terrain-output <exact-new-dry-MTR2>
    python -B tools/forever-casc/verify_modern_terrain.py --sixth-tile
    python -B tools/forever-casc/verify_modern_mesh.py --sixth-tile

错误身份、错误路径、重复输出、dry 单独 MLQ2、伪截断湿图块与假液体均拒绝；
已验证第四和第五 MTR2 的原 hash/液面/mesh 完整回归。普通/native Release（probe、runtime、
mmaps_generator）、CASC2/2、Python72/72、协议候选1/1、style通过。
本阶段无旧 MAPS/MMAP 生成。D8e 使用新的 MTR2 + 第六原生 VMAP 实际生成独立 MMAP；
液体0，65440地面三角面，地下候选需用原生 WMO floor-conditioned 的真实细部路径，
不以地表高度为失败判据或自动抬升保存 Z。
