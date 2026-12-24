# P1-D7b 第五图块实验性 raw 碰撞导出

## 范围和设计

仅 Map1(30,12)（WDT782779/ADT784305/784306/784307）启用新命令
--fifth-collision-tile-output，输出至仅本地的新空 verification/start-collision-1-30-12-raw。
旧 dry 命令禁止此图块。复用已有预算、模型去重、注册表、全闭合后写入机制。根 111098、
父 138950、13 组和451定义，以及根112832、父163142、11组和184定义，与 D7a/D2 证据一致。
后者全局 set0(0,27) 与 set1(27,157) 并集184，保留索引0..183，不能丢前27项。

仅使用显式第五根许可，并再次检查根标识、组次序、四湿组的具体 flags、维度、湿码、干码、高位、
type13 材质 WDC5 Material=1/Flags=1/LVF=0/SoundBank=0。保持 ResolveWmoLiquidType 和默认
SerializeRawWmo 拒绝 legacy wet；独立源指纹覆盖 MLIQ 头、全部高度字节与 tile flags，
不使用只取首湿格的猜测。保持原始高位标志，不将其当作类型。其余 dry group 仍严格验证。
不允许未知组、混码、缺失或重复索引；root/parent/实际定义与 set 并集闭合后，按旧布局写 raw
VMAP048 的 LIQU 块（type、原30字节头、4字节高度、全部 flag byte）。

依赖 D7a 读源证据、现有 VMAP 序列化、CASC 和 WDC5。目标为434 direct、2 WMO、
181 embedded，617碰撞实例；原始 D2 源模型并集122、24组。不得生成旧 MAPS，当前不生成 native VMAP
或 MMAP。原始客户端只读，生成目录不提交。

## 验收

- 普通/native 编译、CTest、Python、style，默认旧导出行为及旧图块回归不变。
- 合成测试拒绝未许可、错误根、错误类型、混码、干码覆盖；独立 Python 验证实际四组 LIQU
  与源指纹/几何计数/定义索引/目录和注册表完全匹配；完整产物文件列表与 hash。
- 错图块和再次写入明确拒绝；只在所有验证通过后提交推送。后续再进行 native assembler 与本地碰撞测试。

## 实际验证

2026-12-24：生成目录 build-forever-casc/verification/start-collision-1-30-12-raw（ignored），
97 文件、685508 字节、617 实例（434 direct、2 WMO、181 embedded）、95 真实有碰撞模型、
38258 个唯一模型三角面。两根分别451/184定义、选中451/184、碰撞32/149。核心源
2856224 字节，加 LiquidType/Material DB2 后2871992 字节。四个 LIQU 源 FNV-1a 64：
111107=15164787253570892205、111108=4033276968924015708、
111109=7595477560253838502、111112=13983518817954338794。
独立 Python 反向重建全部可表达字节与源指纹一致，150湿格、56干格所有原标志保留。

- dir_bin SHA256: f013ed4623d68956d3c8b2ba9637df121a4401d4c39cd72e7b136bf15fd2032f
- registry.json SHA256: 18f3f3dd77dbefb5891c36f383e2e439691ec4b942ceb7feaae0d15e6a2c05b3
- 原 MTR2 SHA256 不变: 25fe91c2903ed4538378874a2b8f6992f05d8d33ed9c49701fa1cc94b9a63190

命令（native Release）：

    forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477 1 30 12 10311.299805 832.463013 --fifth-collision-tile-output <exact-new-raw-dir>
    python -B tools/forever-casc/verify_dry_collision_tile.py build-forever-casc/verification/start-collision-1-30-12-raw --fifth-tile

普通/native 编译成功，CASC CTest 2/2、Python 62/62、style通过。真实第二、三、四图块
raw independently 315/985/544实例与之前 hash 一致。旧 dry 模式调用第五、第五模式调用第四、
重复写入三个负例均 exit1，97文件 hash 未变化。未生成 native VMAP/MMAP，未授权入场。
