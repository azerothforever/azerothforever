# P5-D6b：现代 GameObjects 位置与显示来源

## 范围

来源为本机 71619 FileDataID 841620，table 13C403A5、layout 44BD453C。
[WoWDBDefs 版本布局](https://github.com/wowdev/WoWDBDefs/blob/master/definitions/GameObjects.dbd)
明确包括名称、三轴位置、四元数旋转、内联 ID、OwnerID 关系、显示 ID、标志、缩放、类型与 phase 字段。
D6a 已验证 1526 条记录、无拷贝及加密。这里在身份相同的完整文件中读取明确的字段，
实际检查压缩规格与关系块，而非依据名字或其他版本猜测布局。

## 实现和边界

- 先检查列元数据及关系块；只支持实测列的压缩类型、宽度和数组长度。
  验证 inline ID 与 source ID 一致，OwnerID 若同时存在 relation 与 inline 列则交叉核对；
  保留原值，不对不能确认属于 Map 的 owner 进行空间匹配。
- 三轴、旋转、缩放使用原始 float32 bit bytes 精确转为有限数值。名称可为空，
  仅在本机进程之间使用有界 hex 编码。显示 ID、类型、phase 原值保留，不推定动态可见性。
- 与实际 71619 Map 目录、显示/文件头目录交叉统计；只在已知 Map 0/1 及六个已验证图块中，
  对八个真实起点、239 旧 GO、同 tile/三维 60m 作有界候选检索。
  同坐标或 <= 0.25m 的邻近记录单独统计，并比较旧 display 候选与现代显式 ID；
  不把数值相同、位置相近或名称一致视为跨版本可靠映射。
- 不写入数据库，不生成实体、不修改客户端、不上传名称、坐标记录或资源。
  输出仅聚合结果，缺失、歧义与未读目录均保留未知。

## 验收

合成数组/位宽、非有限、关系范围、错误 ID/布局、近邻与同坐标测试；实际全量 1526 记录与已验证旧候选对照，
普通/native Release、Python、CTest、风格及 Git diff 通过。

## 实际结果（2026-12-25，71619）

实际 packed offset 32，OwnerID 13-bit signed inline（列4），DisplayID 18-bit signed inline（列5）。
独立 relation 12220 字节 = 12 字节 header + 1526 对记录索引和值，逐行与 inline OwnerID 完全相符；
无重复、越界或大小异常。位置/旋转为直接 3/4 个 float32，全部有限；原始 type/phase 不赋予语义。

| 统计 | 记录数 |
| --- | ---: |
| 现代 GameObjects 全量 | 1526 |
| OwnerID 位于可读 Map 目录 | 1059 |
| 原始 OwnerID 为 0/1 | 716 |
| 六个已验证图块 | 6 |
| 八起点 60m 内独立现代记录 | 2（4 组起点组合） |
| 239 个旧 GO 中 0.25m 内唯一现代候选 | 2 |
| 上述近邻且原始显示 ID 相同 | 2 |

两组距离分别 **0.002469m、0.002485m**，无现代或旧记录多重匹配；
两者模型头均 MD21，原始三个 phase 字段均为零，均处于 60m 实验范围。
不是精确重合，仍不据此认定 phase、渲染或真实现代服务器 spawn。
全 1526 条显示引用：1524 MD21、2 WMO v17；1421 非空名称、37 唯一原始 OwnerID；
原始 type 5/38/48 计数 1521/2/3，phase 全零 911、非零 615，均不作语义推定。
普通 CASC Release 2/2、native Release terrain1/1、Python100/100、style/diff 通过。
聚合 ignored `build-forever-casc/verification/modern-gameobject-source-71619.json`。
下一阶段直接验证六个现代客户端对象位置的实际地形、静态几何及两个近邻对应证据，仍保持离线候选边界。
