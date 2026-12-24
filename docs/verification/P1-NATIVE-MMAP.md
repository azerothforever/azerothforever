# P1-V9B 原生 MMAP 验证记录

目标客户端 1.60.1.71619；Map 0 tile (32,48)，core/server grid (48,32)。采用现有 Recast/Detour 生成器默认配置，实际单图块输入，未修改客户端与原生导航算法。

## 复现

```powershell
cmake --build build-forever-native --config Release --target mmaps_generator --parallel 4
$root = (Get-Location).Path
$dir = Join-Path $root 'build-forever-casc/verification/mmap-tile-0-32-48'
New-Item -ItemType Directory -Force -Path "$dir/maps", "$dir/vmaps", "$dir/mmaps" | Out-Null
Copy-Item -LiteralPath "$root/build-forever-casc/verification/maps/0004832.map" -Destination "$dir/maps/0004832.map"
Copy-Item -Path "$root/build-forever-casc/verification/mixed-tile-0-32-48-vmaps/*" -Destination "$dir/vmaps"
Push-Location $dir
& "$root/build-forever-native/bin/Release/mmaps_generator.exe" 0 --tile '32,48' --threads 4 --silent --config "$root/src/tools/mmaps_generator/mmaps-config.yaml"
Pop-Location
Set-Content -LiteralPath "$dir/mmap-probe.conf" -Value @('[worldserver]', 'DataDir = "."') -Encoding ascii
cmake --build build-forever-native --config Release --target forever_runtime_probe --parallel 4
& .\build-forever-native\bin\Release\forever_runtime_probe.exe build-forever-casc/verification/maps/0004832.map build-forever-casc/verification/mixed-tile-0-32-48-vmaps $dir
```

原 `mmaps_generator` 发现 1 map / 1 tile，构建、加入和写入网格全部成功。输出仅保留在 ignored 目录：

| 文件 | 字节 | SHA256 |
| --- | ---: | --- |
| 000.mmap | 28 | 2a2fe194f90166e7e20f4bcb23a6039f65f3cba5f309b9f9d26f8044d0ec6842 |
| 0004832.mmtile | 1065536 | b01b24da807a16a9c502be314109e34fd5229922c0e9b1c61f88c076b2d3b509 |

## 运行时结果

```text
mmap_tiles=1 polygons=5442 ground=5078
native_mmap_path=true polygons=2 points=2 start_world=-8949.9502,-132.492996,83.7788086 end_world=-8941.9502,-127.492996,83.8844681
native_runtime_verified=true
```

核心 `MMapMgr` 成功从文件加载地图与 tile，生成真实 Detour query；使用 NAV_GROUND、真实地形世界坐标、严格的小搜索范围，起始和结束投影有效，路径经过两个 polygon 且到达目标，直线路径起终点均与投影一致，未截断。之前的 4,469 个 VMAP 实例及地形、水面、洞、碰撞、视线查询继续通过；native 与 standalone CTest 各 2/2。单 tile 缺少相邻地形边缘，不能据此推断整个世界可导航；客户端登录仍未验证。
