# wx-fast-extract

**164 行单文件 C++20 · 24 核无锁并行 · 百倍速微信 4.x 明文 SQLite 聊天记录提取与脱敏导出引擎**

> 严格只读（`mode=ro&immutable=1` + 源 `.db` `mtime`/大小首尾硬校验），零第三方源码依赖，运行时动态加载系统已有 `sqlite3.dll`、`libzstd.dll` 与 Windows `bcrypt.dll`。

---

## 核心基准数据（24 核 x64 Windows 实测）

在真实规模数据集（**526 个有效会话 / 386,612 条消息 / 107,611 条 Zstd 压缩块 / 240 MB SQLite 快照**）上的 5 轮端到端进程墙钟实测：

| 对比维度 | 传统多脚本 Python 方案 | `wx_core.cpp`（本项目） | 提升倍数 |
| :--- | :---: | :---: | :---: |
| **源码体量** | 6,153 行（305.9 KB） | **164 行**（单文件，零外拆 `.hpp`） | **37.5× 精简** |
| **全库统计耗时（`--stats`）** | 16.864 s | **~118 ms**（端到端含进程启动，引擎内 ~97 ms） | **~142× 提速** |
| **全量脱敏导出 526 会话（`--export-all`）** | 数十秒级 | **~265 ms**（TXT / JSONL / MD） | **全量毫秒级** |
| **单会话精准导出（`--export`）** | 秒级 | **< 40 ms** | **即时响应** |

---

## 核心能力

- **零写入安全守卫**：只读 URI（`mode=ro&immutable=1` + `PRAGMA mmap_size=268435456`）打开数据库，运行首尾对备份目录下所有 `.db` 文件做 `mtime` + 大小指纹比对，保证源备份 100% 零改动。
- **MD5 会话表自动路由**：自动解析 `contact.db` 与 `message_*.db` 的 `Name2Id`，利用 Windows `BCryptHash` 硬件 MD5 映射全部 `Msg_<md5(username)>` 表，自动过滤公众号（`gh_*`）与系统服务号。
- **24 核工作窃取 + 大表分片**：直接读取 `sqlite_sequence` 一次拿齐表名与最大 `local_id`，对超 4,000 行大表按 `local_id` 切块降序（LPT）调度，跨分片按 `server_id`（无 `server_id` 回退复合指纹）精准去重。
- **WCDB Zstd 自动解压**：检测 `WCDB_CT_message_content == 4` 或 Zstd 魔数 `\x28\xb5\x2f\xfd`，支持单帧直解与流式 `ZSTD_decompressStream` 回退。
- **全 `local_type` 解码与转账状态机**：
  - 文本（`1`）、图片/语音/视频/表情（`3/34/43/47`）、位置（`48`）、音视频通话时长（`50`）、系统（`10000`）、拍一拍（`266287972401`）、引用回复（`244813135921`）、文件（`25769803825`）、合并转发（`81604378673`）、代付卡片与通用卡片；
  - 针对转账（`8589934592049`）严格按 `<transferid>` + `<paysubtype>`（`1`=发起、`3`=收款、`4`=退还）配对去重，自动过滤群内第三方转账，杜绝双倍计账与退还误算。
- **零正则高速隐私脱敏**：导出前对正文、发言人名与文件名统一线性扫描脱敏 `sk-*` API Key、11 位中国大陆手机号与 18 位身份证号，并采用 Howard Hinnant 整数算法 O(1) 输出 UTC+8 时间戳。

---

## 为什么能提速 140×+（4 个关键工程洞察）

1. **打掉 `sqlite3.dll` 全局锁（单点提速 ~12×）**：Python 发行版自带的 `sqlite3.dll` 默认开启 `SQLITE_CONFIG_MEMSTATUS=1` 且编译带 `SQLITE_OMIT_AUTOINIT`。必须先调用 `sqlite3_config(SQLITE_CONFIG_MEMSTATUS, 0)` + `sqlite3_initialize()`，再以 `SQLITE_OPEN_NOMUTEX`（`0x8041`）多线程并发打开，否则 24 核会全部堵死在单一内存统计全局互斥锁上。
2. **`sqlite_sequence` 单 SQL 分片**：用一条 `SELECT name, seq FROM sqlite_sequence WHERE name LIKE 'Msg_%'` 替代数百次 `SELECT MAX(local_id)`，毫秒级拿到全部大表分片边界。
3. **定深 2 层只读守卫**：跳过备份目录下上万张媒体图片，定深检查 `YYYY-MM-DD/<subdir>/*.db`，将只读完整性校验从 `630 ms` 压至 `0.6 ms`。
4. **热循环零 `std::regex` 与媒体跳解压**：对 1v1 固定占位媒体（图片/语音/视频/表情）跳过无意义的 Zstd 解压，XML 标签抽取、脱敏与日期格式化全部纯手写线性字节扫描。

---

## 编译与使用（Windows x64）

### 环境要求
- Visual Studio 2022 / Build Tools（C++20 x64 工具集）
- 运行时动态库（无需头文件或 `.lib`，`wx_core.exe` 启动时自动探测 `PATH`、环境变量或默认安装路径）：
  - `sqlite3.dll`（x64，如 Python 3.x 安装目录 `DLLs\sqlite3.dll`；可用 `WX_SQLITE3_DLL` 指定）
  - `libzstd.dll`（x64，如 Git for Windows `mingw64\bin\libzstd.dll`；可用 `WX_ZSTD_DLL` 指定）

### 一键编译
```cmd
build.cmd
```

### 命令行用法
```powershell
# 1. 全库体检统计（自动识别备份根目录下最新 YYYY-MM-DD 快照，也可直接传单个快照目录）
.\wx_core.exe --backup "D:\MyWeChatBackup\backup" --self "wxid_your_id" --stats

# 2. 按备注名/昵称或 wxid 毫秒级导出单个会话（支持 txt / jsonl / md）
.\wx_core.exe --backup "D:\MyWeChatBackup\backup" --self "wxid_your_id" --export "张三" --fmt md --out .\zhangsan.md

# 3. 24 核全量脱敏导出所有会话到目标目录
.\wx_core.exe --backup "D:\MyWeChatBackup\backup" --self "wxid_your_id" --export-all .\exports --fmt jsonl
```

也支持通过环境变量 `WX_BACKUP_DIR` 与 `WX_SELF_WXID` 传参，避免命令行重复输入。

---

## 免责与隐私声明

- 本工具**不包含任何微信解密、内存读取、Hook 或逆向破解功能**，仅以只读方式解析用户自行合法备份到本地的明文 SQLite 4.x 数据库（如 `contact/contact.db`、`message/message_0.db`、`message/message_1.db`）。
- 请妥善保管你的个人聊天记录，切勿将导出的聊天文件或原始数据库上传至任何公共仓库。
