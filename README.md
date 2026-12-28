# AI Tank Battle（C++17 + Raylib + DeepSeek）

一个使用 **C++17 + Raylib** 从零实现的 2D 俯视角坦克大战 Demo：包含完整游戏循环、砖墙/钢墙/基地、子弹对象池、规则 AI（视线射击 + Dijkstra 寻路）、**真实接入 DeepSeek 大模型的 AI 指挥官**、战斗日志和无窗口自测。

![游戏截图：DeepSeek vs DeepSeek](docs/screenshot.png)

## 当前已实现功能

- **游戏核心**：网格地图、坦克四向移动与转向、射击冷却、子弹飞行、砖墙可破坏、钢墙不可破坏、蓝红双方基地、血量与胜负判定
- **碰撞检测**：子弹分步推进（防止高速穿墙）、子弹与砖墙/钢墙/基地/坦克碰撞、坦克与地图/坦克碰撞
- **子弹对象池**：固定 64 槽位 `BulletPool`，复用槽位，避免运行中频繁分配/释放
- **规则 AI（RuleAi）**：
  - 与敌方坦克或基地同排/同列且中间无钢墙/基地阻挡时，转向并开火（砖墙会被打穿）
  - 否则在 25×19 网格上使用 Dijkstra 寻路（空地代价 1、砖墙代价 6、钢墙/基地不可通行）
  - 路径下一格是砖墙时，朝砖墙开火破墙
  - 目标优先敌方坦克，坦克被毁后转向敌方基地
- **大模型 AI（ModelAi，已真实调用 DeepSeek API）**：
  - 通过 Windows 自带 **WinHTTP** 以 HTTPS POST 调用 OpenAI 兼容的 `/chat/completions` 接口，不引入第三方 HTTP/JSON 库
  - 将战场压缩成文本快照：双方位置/朝向/血量、基地状态、在途子弹、相邻格、四向射线扫描、25×19 地图
  - 模型返回 JSON 指令 `{"move":"up|down|left|right|none","shoot":true|false,"reason":"..."}`，由 `Game` 统一校验与执行
  - **异步非阻塞**：HTTP 请求在后台线程执行，主循环 60FPS 不受影响；流水线式提前抓取下一张快照
  - **超时 / 非 200 / JSON 解析失败自动降级 RuleAi**，保证游戏不会卡死，并在 HUD 与日志中显示错误原因
  - 通过 `response_format=json_object` 约束输出；关闭 DeepSeek thinking 模式降低延迟
- **五种模式**：玩家 vs 规则 AI、规则 AI vs 规则 AI、玩家 vs DeepSeek、DeepSeek vs 规则 AI、DeepSeek vs DeepSeek
- **战斗日志**：写入 `logs/battle_YYYYMMDD_HHMMSS.log`，记录开局、AI 决策（含模型原因）、开火、命中、破墙、基地被毁、胜负统计
- **可视化 HUD**：双方 AI 名称、血量条、当前决策来源/动作/原因、战斗统计、模型状态
- **无窗口自测**：
  - `--selftest`：规则 AI vs 规则 AI，固定 60Hz 步长跑完整局
  - `--model-selftest [秒]`：DeepSeek(蓝) vs RuleAI(红)，真实实时对局
  - `--model-duel [秒]`：DeepSeek vs DeepSeek，真实实时对局
  - `--model-info`：检查模型配置是否加载成功（密钥脱敏显示）

## 操作说明

| 按键 | 功能 |
| --- | --- |
| `W A S D` / 方向键 | 移动与转向 |
| `Space` / `J` | 开火 |
| `1` | 玩家 vs 规则 AI |
| `2` | 规则 AI vs 规则 AI |
| `3` | 玩家 vs DeepSeek（大模型 AI） |
| `4` | DeepSeek vs 规则 AI |
| `5` | DeepSeek vs DeepSeek（模型自动对战演示） |
| `R` | 重开当前模式 |
| `P` | 暂停 / 继续 |
| `Esc` | 退出 |

## 模型配置

配置文件：`config/model.json`（已加入 `.gitignore`，不会提交到 Git）。可从 `config/model.example.json` 复制后修改：

```json
{
  "provider": "DeepSeek",
  "base_url": "https://api.deepseek.com/chat/completions",
  "model": "deepseek-flash",
  "api_key": "sk-你的密钥",
  "api_key_env": "DEEPSEEK_API_KEY",
  "timeout_ms": 8000,
  "action_ms": 450,
  "request_delay_ms": 120,
  "max_tokens": 200,
  "temperature": 0.2,
  "json_mode": true,
  "disable_thinking": true
}
```

- 也可以用环境变量 `DEEPSEEK_API_KEY` 提供密钥，环境变量优先于配置文件。
- `base_url` 需为 **OpenAI 兼容** 的 `/chat/completions` 接口；如果只填域名或 `/v1`，程序会自动补全。
- `action_ms`：一条模型指令的执行时长；`request_delay_ms`：指令开始执行后多久抓取下一张快照。
- 其他 OpenAI 兼容模型可改 `base_url` / `model`；若服务商不支持 `thinking` 或 `response_format`，把 `disable_thinking` / `json_mode` 设为 `false`。

## 构建与运行

环境：Windows + VS Code + MinGW-w64 GCC 8.1.0 + Raylib 5.5（位于 `..\third_party\raylib`）。

### 方式一：VS Code

打开本文件夹，按 `Ctrl+Shift+B` 执行 `TankBattle: Build`，再在“终端 → 运行任务”里选择 `TankBattle: Run` 或 `TankBattle: Selftest`。

### 方式二：PowerShell

```powershell
# 编译（自动复制 raylib.dll 与 MinGW 运行时 DLL 到 build 目录）
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1

# 运行游戏（默认 mode 1：玩家 vs 规则 AI）
powershell -ExecutionPolicy Bypass -File .\scripts\run.ps1

# 直接以指定模式启动：1=玩家vs规则 2=规则vs规则 3=玩家vsDeepSeek 4=DeepSeekvs规则 5=DeepSeekvsDeepSeek
powershell -ExecutionPolicy Bypass -File .\scripts\run.ps1 -Mode 5
# 或者
.\build\TankBattle.exe --mode 5

# 规则 AI 自测
powershell -ExecutionPolicy Bypass -File .\scripts\run.ps1 -SelfTest

# 检查模型配置（密钥脱敏）
.\build\TankBattle.exe --model-info

# 真实调用 DeepSeek：模型 vs 规则 AI（最多 30 秒）
.\build\TankBattle.exe --model-selftest 30

# 真实调用 DeepSeek：模型 vs 模型（最多 40 秒）
.\build\TankBattle.exe --model-duel 40
```

生成的程序位于 `build\TankBattle.exe`，日志位于 `logs\`。

### 环境适配说明

- 本机 GCC 8.1 使用 msvcrt 运行时，而 Raylib 5.5 官方 MinGW 预编译静态库基于 UCRT，直接静态链接会报 `__imp__wassert` 未定义或运行时崩溃（`0xC0000005`）。因此项目改用 **动态库 `raylib.dll`**（链接 `-lraylibdll`），构建脚本会自动把 `raylib.dll`、`libgcc_s_seh-1.dll`、`libstdc++-6.dll`、`libwinpthread-1.dll` 复制到 `build` 目录，双击 exe 也能运行。
- 大模型 HTTP 客户端使用 WinHTTP（链接 `-lwinhttp`），无需安装 libcurl / OpenSSL。
- `scripts/*.ps1` 请保持纯 ASCII（或保存为 UTF-8 with BOM）：Windows PowerShell 5.1 会把无 BOM 的 UTF-8 中文注释按 GBK 解析，可能吞掉换行导致下一行代码失效（本次实际踩过）。

## 目录结构

```text
TankBattle/
├── src/
│   ├── Types.h          基础类型：Vec2、Direction、AiDecision、PlayerInput
│   ├── Map.h/.cpp       网格地图、障碍布局（中心对称公平）、砖墙/基地查询
│   ├── Tank.h/.cpp      坦克状态：格子坐标、平滑移动、冷却、血量、碰撞箱
│   ├── Bullet.h/.cpp    子弹结构与固定容量对象池
│   ├── AiController.h   AI 决策抽象接口（策略模式）
│   ├── RuleAi.h/.cpp    规则 AI：视线判定 + Dijkstra 寻路 + 开火逻辑
│   ├── ModelConfig.h/.cpp 模型配置读取（JSON、环境变量、默认值）
│   ├── JsonUtil.h/.cpp  轻量 JSON 转义与字段提取（支持 \uXXXX）
│   ├── HttpClient.h/.cpp WinHTTP HTTPS POST 客户端
│   ├── ModelAi.h/.cpp   大模型 AI：状态快照 + 异步请求 + JSON 解析 + 降级
│   ├── BattleLogger.h/.cpp 战斗日志
│   ├── Game.h/.cpp      游戏主循环逻辑、回合重置、模式与 AI 创建、碰撞与胜负
│   ├── Renderer.h/.cpp  Raylib 渲染与 HUD
│   └── main.cpp         入口、输入处理、模式切换、自测
├── scripts/
│   ├── build.ps1        编译 + 复制运行时 DLL
│   └── run.ps1          运行 / 自测
├── .vscode/             tasks.json、launch.json、c_cpp_properties.json
├── config/
│   ├── model.example.json  配置模板
│   └── model.json          本地真实配置（gitignored）
├── docs/                截图与简历/面试说明
├── logs/                运行生成的战斗日志
└── README.md
```

## 架构要点（面试可讲）

1. **游戏循环**：`main` 固定 60 FPS，读取输入 → `Game::Step(dt)` → `Renderer::Draw`；`dt` 上限 0.05s，避免卡顿造成逻辑穿透。
2. **格子逻辑 + 平滑表现**：坦克逻辑坐标是 `(cellX, cellY)`，移动时在相邻格中心之间插值 `0..1`；因此坦克天然在通道中心，AI 寻路与碰撞简单可靠。
3. **AI 与游戏解耦**：AI 只返回 `AiDecision{hasMove, moveDir, shoot, reason}`，由 `Game` 统一校验冷却、活动子弹数、碰撞后再执行。`RuleAi` 与 `ModelAi` 实现同一个 `IAiController`，主循环无感知。
4. **大模型异步决策**：`ModelAi::Decide` 每帧只做轻量工作：轮询共享结果、倒计时、决定是否发起下一次请求；HTTP 在 detached 线程中执行，结果通过 `shared_ptr<RequestState> + mutex` 回传。网络延迟不会卡住 60FPS 游戏循环。
5. **快照与流水线**：每条指令生效后延迟 `request_delay_ms` 抓取下一张快照并发出请求，使请求 RTT 与指令执行窗口重叠；若回包变慢，指令到期后原地等待，不会让过期指令一直执行。
6. **鲁棒性**：模型返回的 `move` 值做白名单校验，`reason` 清洗为可显示 ASCII；HTTP 错误、超时、非法 JSON 一律降级到 `RuleAi` 并把错误原因显示在 HUD/日志。`response_format=json_object` + `thinking=disabled` 降低延迟并避免思考 token 挤占输出导致 JSON 截断。
7. **寻路**：`RuleAi::Decide` 中使用 Dijkstra，砖墙设高代价（6），让 AI 在“绕路”和“打墙”之间做选择；钢墙和基地不可通行。
8. **对象池**：`BulletPool` 固定 64 个槽位，`Spawn` 查找 `active == false` 的槽位复用；日志/HUD 中能看到池内活跃数量。
9. **日志与自测**：所有关键事件带时间戳落盘，`--selftest` 可以无窗口跑完整局；`--model-selftest` / `--model-duel` 可真实请求模型做端到端回归。

## 已知限制与下一步

- 当前只实测了 DeepSeek（`deepseek-flash`）官方接口；配置结构兼容其他 OpenAI 兼容模型，但未逐一验证。
- 规则 AI 是零延迟完美瞄准，`DeepSeek vs RuleAI` 中模型通常处于下风（延迟 + 无精确弹道计算）；演示建议用 `3`（玩家 vs DeepSeek）或 `5`（DeepSeek vs DeepSeek）。
- `DeepSeek vs DeepSeek` 单局可打到 40 秒以上，适合录屏展示；每次模型回复都会消耗少量 token。
- 可扩展方向：多厂商模型同台（按 `provider` 配置多个 AI 实例）、决策耗时/胜率统计、战斗回放、模型提示词与状态压缩消融实验。
- 如需迁移到 Unity/C#：保留 AI 决策接口、状态序列化协议、日志模块，用 MonoBehaviour / UnityWebRequest / ObjectPool 替换渲染、HTTP 与内存管理部分。
