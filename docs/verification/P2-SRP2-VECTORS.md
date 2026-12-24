# P2-C1A：现代 SRP v2 独立 synthetic proof fixtures

由参考 ForeverCore 719197e `SRP6.cpp` / `SRP6.h` 的 BnetSRP6v2<SHA256> 结构推导；Python 标准库 `hashlib` 和大整数 `pow` 独立计算，不依赖待实现 C++ 服务。测试中使用固定 synthetic local 名称、密码、salt 和 a/b，所有数据专为回归测试，严禁用于运行时随机数或实际账号。

```powershell
python tools/forever-protocol/verify_srp2_vectors.py --write
python tools/forever-protocol/verify_srp2_vectors.py
```

实际运行生成并逐字重验 `srp2_vectors.h` 成功，两种 PBKDF2 SHA512 高位符号解释均覆盖。每次独立计算客户端与服务端共享 S 并验证相等，再计算 verifier、A/B、M1、M2。它只是独立互操作证据，不是生产密码证明实现，也未让客户端登录；接下来原生 C++ 与此 fixture 比对和拒绝重放后方可接入 HTTPS 服务。
