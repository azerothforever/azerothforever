# P3-C2 — 现代 World TCP 传输与真实回环握手验收

## 范围

复用已验证的 ModernWorldFrame、ModernWorldAuthPacket、ModernWorldAuthGate、RecordCipher；提供每连接独立 Boost.Asio TCP transport，不打开正式监听器、不自动加入 legacy worldserver。目标正式客户端的 opcodes、合法 build variant key、服务器签名与客户端 trust 未独立认证，生产仍不提供 WorldJoin。仅测试使用运行期生成的合成 grant/HMAC/Ed25519，绝不复制或使用参考私钥或跳过验证，也不修改客户端。

## 传输状态与资源边界

- 连接构造显式接收 socket、不可复制 gate、authenticated plaintext handler、认证工作池引用和正值 timeout。空 gate/handler/worker 不允许。接受 socket 的监听器负责回环限制及连接数上限；transport 自身不 bind。每连接 strand 串行，socket 发送 reference V2 server greeting 后精确读取 client greeting 固定长度。无需扫描或猜测 greeting，因只读所需长度可保留合包后的 frame 在 socket buffer。
- 根据 gate 状态选择 frame protection（绝不依据 tag 自动降级）；header 16 bytes 精确异步读取，DecodeFrame 验证长度和明文 tag，再按严格 RequiredBytes 读取剩余 payload，最大普通帧 <0x10010。拒绝异常/部分失效、错 greeting、错误 opcode、超长，断开且无回复。每次只保留一帧和一回复，写完才能读下一帧，不使用未认证的 opcode 或发送半帧。
- Greeting 调用 gate 生成 challenge，AuthSession 的有界合法 verifier 在独立固定容量 worker 执行（复用已验证 BoundedDispatch）；保留拥有输入的 connection，超时/Stop 设置 atomic cancel，未开始的排队任务跳过，已执行任务不向已关闭 socket 返回结果。strand 恢复后清理 input/输出；worker 访问 gate 期间 IO Close 不并发擦除 gate，待 job 完成或析构关闭。满载即关闭。不允许同步数据库访问 IO 线程。
- Auth response 为 signed enable notification；只有 gateway 验证/签名通知且收到单次 plaintext ACK 才启用 AES-GCM。之后仅在 tag 校验成功的 plaintext（含4字节 opcode）送给显式 authenticated handler，handler 只处理 test/未来已验证客户端的 opcode。nullopt 拒绝并关闭；engaged empty 不回复；非空 plaintext 经 gate.Seal 后发送。内存仅保留必要数据，input/output 在异步完成或析构时 OpenSSL_cleanse；异常及密文错误关闭而非降级。
- 每阶段 deadline（greeting、完整 frame、worker、write/idle），不能单字节不断延长一个 frame 的 deadline；关闭取消 timer/socket，不碰其他进程。worker lifetime 由 owner 管理，StopAccepting、关闭连接、drain worker 和 IO 后再析构。仅真实回环测试，默认用户正式 worldserver 不启用该入口。

## 真实 TCP 验收

1. 127.0.0.1 OS ephemeral listener + 独立客户端 socket；逐片发送 greeting 与认证 plaintext，合包 ACK + first encrypted frame，校验 server challenge 和合成 HMAC proof、独立 Ed25519 验签；只有正确 ACK 后可交换双向 AES-GCM records，客户端独立使用已验证 counter=2；已认证 handler 计数正确，不出现未授权 payload。
2. 未知 greeting、非法/超长 frame、错 proof、错误/前置 ACK、篡改/重放 encrypted、超时部分 frame、worker queue 满/排队超时取消后不调用 verifier 与 gameplay：全部通过真实 TCP/超时关闭验证。
3. 继续全量协议回归，记实际 test 结果与提交。仍不能据此声称目标正式 71619 login/world/角色操作已可用；合法 build/auth trust 和实际 join 另行验收。


## P3-C2 真实验收（2026-12-24）

Win64 Release 真实 localhost TCP server/client 夹具通过：V2 greeting 固定长度，分片 greeting 与 AuthSession，真实 CSPRNG synthetic grant、HMAC 独立证明与 Ed25519 公钥独立验签，ACK 与首条 AES-GCM record 同包发送、双向 counter=2 和合法 authenticated handler 一次。真实 TCP 重放/篡改、恶意 greeting/长度、部分帧 deadline、错 proof、已满 worker、排队超时均关闭。追加错序 ACK、ACK 前密文与已开始验证任务 timeout 后不回传、无 gameplay 分派，最终独立 TCP 程序退出0。gate/TCP 专项 2/2（2.14 秒）、完整回归 19/19（61.53 秒），追加负面专项复测成功。未创建正式 worldserver 监听器、未开启 BNet RealmJoin，未使用真实/参考私钥或改客户端。
