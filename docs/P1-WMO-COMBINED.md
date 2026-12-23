# P1-V7D：真实 WMO 父几何与内嵌 M2 联合原生装配

## 目标

使用已实测 root 107202 / MODF 10228（1 group、1,752 个唯一 BSP 三角形、2 个内嵌碰撞 M2），将 P1-V7C 两条实际 M2 及父 WMO 的真实碰撞模型共同写入同一 dir_bin 与原生 tile。获得与当前核心相容的混合 M2/WMO 文件，后续才合并其它 7 WMO 和顶层 M2。

## 原生格式与边界

- 复用 P1-V6 `SerializeRawSingleWmo`，但只有父子实例已完整核验的调用才能允许有 doodad 定义/引用的 WMO；其他 dry/wet 单组样本原有拒绝条件保持。root 107202 flags=0 且无 MLIQ，实测 groupLiquid 非零；仅支持旧格式 raw 15 所代表的无液体 sentinel（先核实实际值）；其他情况不得按干组输出。
- 父 WMO 仍使用真实原始 UniqueId、MODF NameSet/bounds/transform，子 M2 复用原生 G3D 和样本隔离 ID；两者不能相同，模型 FileDataID 不能冲突。输出仅限新的空 verification 子目录；不附加或覆盖现有产物。
- 根项目可选 native CASC 工具通过 `--wmo-combined-output <directory>` 输出 parent + children；旧 `--wmo-embedded-output` 仍只输出内嵌样本，互不改变已有数据。
- 新增混合 verifier，按 dir_bin flags=1(M2)/4(WMO) 解析不同长度的实例，核验 raw 模型集合、M2 与 WMO 真实顶点/索引；原生 tile flags=5/4、相同 transform、WMO 原始 bounds、M2 原生有效 bounds、唯一树引用。原生 VMO 使用已验证 decoder 对照 root、group、mesh 和 LIQU（干组为 0）。不将单一类型 verifier 错用于混合实例。

## 验收

1. 用户授权的 native/standalone CTest 通过，增加 legacy dry sentinel、父必须显式允许已验证嵌入、未知液体/省略子实例拒绝的 fixture。
2. 实测 107202 真正的 groupLiquid/raw root flags；原生生成 1 WMO + 1 M2 模型和 3 实例；父 1,752 三角形、子模型 12 三角形，独立 verifier 对所有数据按类型校验，父子引用均完整。
3. 保持现有 P1-V6/V7A/V7C 产物回归通过。所有实验文件不提交；提交符合项目双语 Angular+Gitmoji 后正常推送 `origin/main`。若 GitHub 临时不可用，保留本地提交，不改安全配置，后续重试。
4. 后续扩展多组 110750/111538 及 7556033/7962574 全复杂 WMO、全 tile 合并与 map-wide ID registry。

## 实际验收

实际 107202 父 WMO 与 2 个内嵌 M2 联合装配并读回，见[实测记录](verification/P1-WMO-COMBINED.md)。
