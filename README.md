# wx-fast-extract

**单文件 C++20 · 多核无锁并行 · 百倍速微信 4.x 明文 SQLite 聊天记录提取与脱敏导出引擎（Windows + macOS 双版本）**

> 严格只读（`mode=ro&immutable=1` + 源 `.db` `mtime`/大小首尾硬校验），零第三方源码依赖，支持全库统计、单会话秒级导出与全量脱敏导出（TXT / JSONL / Markdown）。

---

## 直接下载（免编译 · 开箱即用）

| 平台 | 预编译下载链接（零外部运行库依赖） | 源码目录 |
| :--- | :--- | :--- |
| **Windows x64** | [下载 wx-fast-extract-windows-x64.zip](https://github.com/1992686510qq-hash/wx-fast-extract/releases/latest/download/wx-fast-extract-windows-x64.zip)（内含 `wx_core.exe` + `sqlite3.dll` + `libzstd.dll`） | [`windows/wx_core.cpp`](windows/wx_core.cpp)（167 行） |
| **macOS (Apple Silicon M1–M4)** | [下载 wx-fast-extract-macos-arm64.tar.gz](https://github.com/1992686510qq-hash/wx-fast-extract/releases/latest/download/wx-fast-extract-macos-arm64.tar.gz)（静态链接 `libzstd`，仅依赖系统内置库） | [`macos/wx_core.cpp`](macos/wx_core.cpp)（173 行） |

> Intel Mac 用户可在克隆仓库后执行 `brew install zstd && ./macos/build.sh` 2 秒本地编译原生 x86_64 版本。

---

## 核心基准数据（24 核 x64 Windows 实测）

在真实规模数据集（**526 个有效会话 / 386,612 条消息 / 107,611 条 Zstd 压缩块 / 240 MB SQLite 快照**）上的 5 轮端到端进程墙钟实测：

| 对比维度 | 传统多脚本 Python 方案 | `wx_core.cpp`（本项目） | 提升倍数 |
| :--- | :---: | :---: | :---: |
| **源码体量** | 6,153 行（305.9 KB） | **167 / 173 行**（单文件，零外拆 `.hpp`） | **36–37× 精简** |
| **全库统计耗时（`--stats`）** | 16.864 s | **~118 ms**（端到端含进程启动，引擎内 ~97 ms） | **~142× 提速** |
| **全量脱敏导出 526 会话（`--export-all`）** | 数十秒级 | **~265 ms**（TXT / JSONL / MD） | **全量毫秒级** |
| **单会话精准导出（`--export`）** | 秒级 | **< 40 ms** | **即时响应** |

---

## 核心能力

- **零写入安全守卫**：只读 URI（`mode=ro&immutable=1` + `PRAGMA mmap_size=268435456`）打开数据库，运行首尾对备份目录下所有 `.db` 文件做 `mtime` + 大小指纹比对，保证源备份 100% 零改动。
- **MD5 会话表自动路由**：自动解析 `contact.db` 与全部 `message_*.db` 分片中的 `Name2Id`，利用 Windows `BCryptHash` / macOS `CommonCrypto` 计算 MD5 映射全部 `Msg_<md5(username)>` 表，自动过滤公众号（`gh_*`）与系统服务号。
- **多核工作窃取 + 大表分片**：直接读取 `sqlite_sequence` 一次拿齐表名与最大 `local_id`，对超 4,000 行大表按 `local_id` 切块降序（LPT）调度，跨分片按 `server_id`（无 `server_id` 回退复合指纹）精准去重。
- **WCDB Zstd 自动解压**：检测 `WCDB_CT_message_content == 4` 或 Zstd 魔数 `\x28\xb5\x2f\xfd`，支持单帧直解与流式 `ZSTD_decompressStream` 回退。
- **全 `local_type` 解码与转账状态机**：支持文本、图片/语音/视频/表情、位置、通话时长、系统、拍一拍、引用回复、文件、合并转发、代付卡片；转账（`8589934592049`）按 `<transferid>` + `<paysubtype>`（`1`=发起、`3`=收款、`4`=退还）配对去重，自动过滤群内第三方转账。
- **零正则高速隐私脱敏**：导出前对正文、发言人名与文件名统一线性扫描脱敏 `sk-*` API Key、11 位中国大陆手机号与 18 位身份证号，并采用 Howard Hinnant 整数算法 O(1) 输出 UTC+8 时间戳。

---

## 为什么能提速 140×+（4 个关键工程洞察）

1. **打掉 `sqlite3` 全局锁（单点提速 ~12×）**：先调用 `sqlite3_config(SQLITE_CONFIG_MEMSTATUS, 0)` + `sqlite3_initialize()`（同时避开 Python `sqlite3.dll` 开启 `SQLITE_OMIT_AUTOINIT` 导致的空指针崩溃），再以 `SQLITE_OPEN_NOMUTEX` 多线程并发打开，彻底消除全局内存统计互斥锁争抢。
2. **`sqlite_sequence` 单 SQL 分片**：用一条 `SELECT name, seq FROM sqlite_sequence WHERE name LIKE 'Msg_%'` 替代数百次 `SELECT MAX(local_id)`，毫秒级拿到全部大表分片边界。
3. **定深 2 层只读守卫**：跳过备份目录下上万张媒体图片，定深检查 `YYYY-MM-DD/<subdir>/*.db`，将只读完整性校验从 `630 ms` 压至 `0.6 ms`。
4. **热循环零 `std::regex` 与媒体跳解压**：1v1 固定占位媒体跳过 Zstd 解压，XML 标签抽取、脱敏与日期格式化全部手写线性字节扫描。

---

## 使用示例

### Windows（PowerShell）
```powershell
# 解压 wx-fast-extract-windows-x64.zip 后直接运行
.\wx_core.exe --backup "D:\MyWeChatBackup\backup" --self "wxid_your_id" --stats
.\wx_core.exe --backup "D:\MyWeChatBackup\backup" --self "wxid_your_id" --export "张三" --fmt md --out .\zhangsan.md
.\wx_core.exe --backup "D:\MyWeChatBackup\backup" --self "wxid_your_id" --export-all .\exports --fmt jsonl
```

### macOS（Terminal）
```bash
tar -xzf wx-fast-extract-macos-arm64.tar.gz
# 首次运行如遇 Gatekeeper 提示，可执行：xattr -dr com.apple.quarantine ./wx_core
./wx_core --backup "$HOME/MyWeChatBackup/backup" --self "wxid_your_id" --stats
./wx_core --backup "$HOME/MyWeChatBackup/backup" --self "wxid_your_id" --export "张三" --fmt md --out ./zhangsan.md
./wx_core --backup "$HOME/MyWeChatBackup/backup" --self "wxid_your_id" --export-all ./exports --fmt jsonl
```

也支持通过环境变量 `WX_BACKUP_DIR` 与 `WX_SELF_WXID` 传参；`--backup` 既可传包含多个 `YYYY-MM-DD/` 快照的根目录，也可直接传单个快照目录。

### 从源码编译
- **Windows x64**（Visual Studio 2022 / Build Tools）：`windows\build.cmd`
- **macOS**（Xcode Command Line Tools + Homebrew `zstd`）：`brew install zstd && ./macos/build.sh`

---

## 免责与隐私声明

- 本工具**不包含任何微信解密、内存读取、Hook 或逆向破解功能**，仅以只读方式解析用户自行合法备份到本地的明文微信 4.x SQLite 数据库（`contact/contact.db` 与 `message/message_*.db`）。
- 请妥善保管个人聊天记录，切勿将导出的聊天文件或原始数据库上传至任何公共仓库。
