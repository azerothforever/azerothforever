# P0 验证记录：WoW Forever 71619 CASC

- 验证日期：2026-12-24（本机时间）。
- 客户端：`C:\wow\World of Warcraft`，`wowf`，CN，1.60.1.71619。
- 项目分支：`main`，探针源码基线 `55ca7ea`。
- CascLib：`52f2edcfad3bf8ba5d88154ae6a1b79348fbe779`（实际检出哈希一致）。
- 工具链：CMake 4.5.2，Visual Studio 18 2026，MSVC 19.52.37032，Windows x64。
- 编译产物：`build-forever-casc/Release/forever_casc_probe.exe`（本地忽略，不进入 Git）。

## 可重复步骤

在工程根目录执行。CMake 4.5 需要给 CascLib 的旧版 CMake 项目提供最低策略兼容性参数。
PowerShell 下需引用包含小数点的参数。

```powershell
$jobs = [int]$env:NUMBER_OF_PROCESSORS
if ($jobs -lt 1) { throw 'Invalid parallel job count' }
cmake -S tools/forever-casc -B build-forever-casc -G 'Visual Studio 18 2026' -A x64 '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
cmake --build build-forever-casc --config Release --target forever_casc_probe --parallel $jobs
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477
```

真实输出：

```text
build=71619 fileDataId=1349477 bytes=9925 format=WDC5
```

相同参数两次读取均成功，退出码 0。Map.db2 的 FileDataID 1349477 来自参考核心的已定位 DB2 元数据。
此次探针验证文件开头 4 字节 magic 和 CASC 记录大小；没有解析完整记录、字段布局或地图数据。

## 负向检查

| 测试 | 预期 | 实际 |
| --- | --- | --- |
| FileDataID = 0 | 参数校验拒绝，退出码 2 | 通过 |
| FileDataID = 4294967295 | 本地文件不存在，退出码 1 | 通过（CascLib error 2） |
| FileDataID = 1349477 | 读取真实 DB2，退出码 0 | 通过 |
| 预检测试（正确、不同 build、配置篡改、缺索引） | 四项通过 | 通过（此前验证） |

## 结论与边界

P0 本地资源探测验收通过：实际 CASC product/build 与 WDC5 magic 已确认。
下阶段 P1 先解析 WDC5 表头、布局哈希、字段信息、记录及 section 边界，再校验 Map.db2 表内容。
尚未验证 WDC5 Record/Section 布局、地图碰撞格式、任何登录认证或世界协议，未编译或启动完整服务端。
不修改客户端，也不提交客户端资源。
