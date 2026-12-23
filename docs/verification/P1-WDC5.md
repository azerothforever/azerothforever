# P1-A/B 验证记录：WDC5 表与地图引用

本机 WoW Forever `1.60.1.71619`、FileDataID 1349477（Map.db2）。
真实 CASC 文件大小 9,925 字节，WDC5，tableHash 0xBD84CD62，layoutHash 0xD43AFAC3。
布局哈希与固定参考 MapMeta 一致。

| 项目 | 结果 |
|---|---|
| 声明记录 | 81 |
| 实际完整读取并验证的记录 | 75 |
| 不可读加密尾部记录 | 6（5 + 1） |
| Field/record size | 26 列、44 字节 |
| 字符串总长度 | 3,249 字节（含不可读尾部） |
| 压缩类别 | none 7 / immediate 4 / common 0 / pallet 9 / palletArray 1 / signedImmediate 5 |
| 实际可读 ID 范围 | 0..3218 |
| 结果 | 部分验证，退出码 3；不可声称完整解析全部 81 条 |

最小语义字段实际输出（未导出 DB2 数据）：

| Map ID | Directory | WdtFileDataID |
|---|---|---|
| 0 | Azeroth | 775971 |
| 1 | Kalimdor | 782779 |

CascLib 读取完整文件时报告 6002，现自动识别加密尾部、严格读取公开前缀，不填零、不凭空生成缺失行。现阶段不引入额外密钥或修改客户端。

## 编译与测试

```powershell
cmake --build build-forever-casc --config Release --target forever_casc_probe forever_wdc5_test --parallel 4
ctest --test-dir build-forever-casc -C Release --output-on-failure
.\build-forever-casc\Release\forever_casc_probe.exe "C:\wow\World of Warcraft" 1349477
```

独立工具与 WDC5 测试目标编译通过。正向 fixture、9 项异常数据拒绝测试、显式加密尾部计数测试通过；真实 Map.db2 返回部分验证状态 3。此结果支持下一步 WDT/ADT 地图数据文件定位，仍不是完整 DB2 解码或服务端登录能力。
