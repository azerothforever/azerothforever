# P1-C6 第三个开局图块碰撞与引用闭合实测

目标 build 71619，Map0 (31,43)，WDT 775971、root ADT 777802、obj0/obj1 777803/777804。只读 source 3,575,710 bytes；742 直接 M2 中 685 有碰撞、57 空碰撞，122 模型；2 父实例、2 WMO roots、19 全保留 dry groups、0 blocked groups；464 选中 embedded（298 碰撞、166 空），直接/嵌入合计 183 unique source models（包括空）。原 collision plan 阻塞 1 父项、dry_candidate=false，未生成 VMAP。

| root / parent | declared / actual | MODS / MODR / retained coverage | set / selected / collision | group / BSP |
|---|---:|---:|---:|---:|
| 110345 / 48527 | 72 / 72 | 72 / 72 / 72 | 0 / 72 / 30 | 13 / 18031 |
| 113862 / 158740 | 434 / 392 | 392 / 392 / 392 | 0 / 392 / 268 | 6 / 13358 |

均 parent flags12、scale1024、child flags0。root 113862 的头声明比实际可解析 MODD 多 42；全部实际索引由 MODS、保留 MODR、all group 独立覆盖，均 reference_closure_verified=true。不补造缺失定义，不改全局拒绝逻辑。下一阶段可针对固定 source identity 和确切 root/parent/actual/selected 约束，设计第三个 dry raw exporter；不继承第二图块的 shortfall 许可，独立验证。

```powershell
python -B tools/forever-casc/verify_collision_plan.py --third-tile
python -B tools/forever-casc/verify_wmo_closure.py --third-tile
python -B tools/forever-casc/verify_wmo_closure.py
python -B -m unittest discover -s tools/forever-casc -p 'test_*.py'
ctest --test-dir build-forever-casc -C Release --output-on-failure
```

默认第二图块仍阻塞 2 父项，CASC2/2 Python42/42 通过；第三图块只有预检证据，未导出游戏资产。
