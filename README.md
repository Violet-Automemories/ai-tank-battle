# AI Tank Battle v3（C++17 + Raylib + DeepSeek）

一个使用 **C++17 + Raylib** 从零实现的 2D 俯视角坦克大战 Demo：包含完整游戏循环、可破坏砖墙、**全钢墙 5 次反弹**（四周边界钢墙也反弹）、**360° 独立炮塔瞄准**、移动中可开火、**四辆外形与固定主动技能各不相同的坦克**、**格子化血量（普通子弹 1 格、激光 2 格）**、规则 AI（360° 视线射击 + Dijkstra 寻路）、**真实接入 DeepSeek 大模型的 AI 指挥官**、战斗日志和无窗口自测。

![开始界面](docs/menu.png)

![游戏截图：Chrono vs Bulwark，格子血条与镜面壁垒](docs/screenshot.png)

## 游戏规则

- **地图**：25×19 网格、中心对称布局；砖墙可被打碎，钢墙不可破坏，蓝红双方各有一座基地。
- **胜负条件**：率先击毁**敌方基地**，或把**敌方坦克血量打空**即获胜；双方同时被击毁则判平局。
- **血量**：用格子表示，一格 = 1 点血。普通子弹命中扣 1 格，折射激光命中扣 2 格；车顶小血条和右侧 HUD 都会同步显示。
- **普通子弹**：沿炮塔方向 360° 直线飞行，撞到砖墙会打碎砖块并消失；撞到内部钢墙或地图四周边界钢墙时按法线反射（任意角度均可反弹），每颗子弹**最多反弹 5 次**，第 6 次撞钢墙时被吸收。
- **反弹风险**：反弹后的炮弹不再占用发射者的直射弹名额，但会**误伤任何坦克**（包括发射者自己），所以近距离贴墙开火可能被自己的跳弹打中。
- **镜头与操作**：炮塔可以独立于车身 360° 旋转，移动中也能瞄准和开火；开始界面用鼠标选择模式、蓝方坦克和红方坦克，进入对局后按固定键位操作（见下方“操作说明”）。
- **技能**：每辆坦克固定绑定一个主动技能，有独立冷却；HUD 会显示 `READY` / `ACTIVE` / `CD` 状态。

## 四辆坦克与固定专属技能

每辆坦克固定绑定 **一个** 主动技能（不再从技能池任选），开局前在开始界面选择蓝方与红方坦克：

| 坦克 | 外形 / 配色 | 血量（格） | 速度 / 射速 | 固定主动技能 | 冷却 | 效果 |
| --- | --- | --- | --- | --- | --- | --- |
| **STRIKER** 突击者 | 琥珀色矩形车身 + 双炮管 | 4 格 | 125 / 0.40s | **RAPID FIRE** 超载速射 | 12s | 2.5s 内射速大幅提升、可同时存在的直射弹提高到 4 |
| **BULWARK** 壁垒者 | 翡翠绿六边形重甲 + 粗短炮管 | 6 格 | 92 / 0.55s | **MIRROR BARRIER** 镜面壁垒 | 15s | 3s 内展开圆形能量壁垒，按法线反弹敌方子弹（含已反弹的炮弹），反弹后归属壁垒者，同样计入 5 次反弹上限 |
| **PRISM** 光棱者 | 青蓝色三角车身 + 长轨道炮 | 4 格 | 112 / 0.48s | **REFRACT LASER** 折射激光 | 10s | 发射 2 格伤害激光，遇钢墙（含边界）最多反射 5 次；被敌方壁垒阻挡；可打砖块/基地/坦克 |
| **CHRONO** 时隙者 | 紫色圆形悬浮车身 + 旋转光环 | 3 格 | 140 / 0.45s | **TIME REWIND** 时间回溯 | 12s | 回到约 2 秒前所在的格子（自动跳过不可站立/被占用的历史位置；无可用历史位置时不消耗冷却） |

- **血量按格计算**：车顶与 HUD 都用格子血条显示，普通子弹命中扣 1 格，激光命中扣 2 格。
- **队伍区分**：蓝/红队伍色用于外轮廓、车身朝向小三角和格子血条；坦克类型由车身形状与专属颜色区分。
- **钢墙反弹（B 方案）**：内部钢墙与四周边界钢墙都会按法线反射子弹（360° 任意角度），每颗子弹最多反弹 **5 次**，第 6 次撞钢墙时被吸收；反弹后的炮弹会误伤任何人（包括发射者），这也是 AI 开火时必须考虑的风险。
- **弹药计数规则**：只有尚未反弹的直射弹占用“同时存在子弹数”，反弹后的炮弹不再占用发射名额，因此速射结束后不会被自己的反弹弹卡死。

## 操作说明

开始界面完全支持鼠标点击选择模式、蓝方坦克、红方坦克并点击 `START BATTLE`，不依赖快捷键。

| 操作 | 功能 |
| --- | --- |
| 鼠标移动 | 360° 转动炮塔瞄准（屏幕上有准星与虚线瞄准指示） |
| 鼠标左键 / `Space` / `J` | 开火（移动中也可以开火，炮塔与车身移动互相独立） |
| `W A S D` / 方向键 | 车身四向移动（车身为网格移动，移动时炮塔仍可独立瞄准） |
| `Q` / `E` / 鼠标右键 | 释放当前坦克的固定主动技能 |
| `1` ~ `5` | 切换模式：1 玩家 vs 规则 AI、2 规则 AI vs 规则 AI、3 玩家 vs DeepSeek、4 DeepSeek vs 规则 AI、5 DeepSeek vs DeepSeek |
| `R` | 重开当前模式 |
| `P` | 暂停 / 继续 |
| `Esc` | 返回开始界面 |

## 当前已实现功能

- **游戏核心**：25×19 网格地图、坦克网格平滑移动、360° 独立炮塔、射击冷却、子弹对象池、砖墙可破坏、钢墙与边界最多 5 次反弹、蓝红基地、格子血量与胜负判定
- **碰撞检测**：子弹按 ≤2.5px 分步推进（防止高速穿墙）；与砖墙/钢墙/基地/坦克碰撞；壁垒按圆形法线反射子弹；坦克与地图/坦克碰撞
- **子弹/墙体对象**：固定 64 槽位 `BulletPool`，复用槽位；`ActiveDirectCountForOwner` 只统计未反弹直射弹
- **激光**：`LaserBeam` 折线渲染，2px 步进射线检测，钢墙反射最多 5 次，实时结算伤害（2 格）
- **规则 AI（RuleAi，v3）**：
  - 使用 `CheckLineOfSight` 在 360° 任意方向寻找可直接命中的目标（优先敌方基地，其次敌方坦克），命中时只设炮塔角度并开火，不要求车体转向
  - 否则在敌方坦克与敌方基地之间用 Dijkstra 选更近的路径（空地代价 1、砖墙代价 6、钢墙/基地不可通行）；下一格是砖墙时炮塔自动瞄准该砖块中心破墙
  - 四辆坦克各自在合适时机释放专属技能（速射/壁垒交火或近身；激光有清晰射击线；回溯残血）
- **大模型 AI（ModelAi，真实调用 DeepSeek API）**：
  - 通过 Windows 自带 **WinHTTP** 以 HTTPS POST 调用 OpenAI 兼容 `/chat/completions`，不引入第三方 HTTP/JSON 库
  - 模型返回 JSON `{"move":"up|down|left|right|none","aim":0-359,"shoot":true|false,"skill":true|false,"reason":"..."}`，`Game` 统一校验并执行
  - 战场快照包含双方坦克类型/位置/格子血量/技能状态、360° 目标方位角与距离、`LineOfSight` 遮挡报告、到敌方坦克/基地的最短路径、在途子弹（角度/剩余反弹次数/是否已反弹）与 25×19 地图
  - **异步非阻塞**：HTTP 在后台线程执行，主循环 60FPS 不受影响；流水线式提前抓取下一张快照；超时/非 200/JSON 解析失败自动降级 RuleAi
  - 反射层在 360° 有清晰射线时自动瞄准并开火，**保留模型给出的移动指令**实现边移动边射击；模型指令向砖墙移动时自动瞄准砖块破墙；技能护栏按坦克类型避免空放
- **五种模式**：玩家 vs 规则 AI、规则 AI vs 规则 AI、玩家 vs DeepSeek、DeepSeek vs 规则 AI、DeepSeek vs DeepSeek
- **战斗日志**：写入 `logs/battle_YYYYMMDD_HHMMSS.log`，记录开局、AI 决策（含 `aim` 角度）、开火、`[STEEL] ricochet/absorbed`、`[BARRIER] reflect/absorb`、`[LASER] fire/blocked by barrier`、`[HIT] cause=BULLET|LASER`、`[SKILL] RAPID_FIRE/MIRROR_BARRIER/TIME_REWIND`、破墙、基地被毁、胜负统计
- **可视化 HUD**：双方坦克名、格子血条、技能状态（READY / ACTIVE x.xs / CD x.xs）、AI 决策来源/移动/瞄准角度/是否开火/原因、战斗统计
- **无窗口自测**：
  - `--selftest [--blue-tank N --red-tank N]`：规则 AI vs 规则 AI，固定 60Hz 步长跑完整局（N：1=Striker 2=Bulwark 3=Prism 4=Chrono）
  - `--bouncetest`：验证四周边界与内部钢墙都反弹且最多 5 次
  - `--model-selftest [秒] [--blue-tank N --red-tank N]`：DeepSeek(蓝) vs RuleAI(红)，真实实时对局
  - `--model-duel [秒]`：DeepSeek vs DeepSeek，真实实时对局
  - `--model-info`：检查模型配置是否加载成功（密钥脱敏显示）

## 验证记录

- 构建：`powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1` → `Build OK`（GCC 8.1.0 C++17，无警告）
- `--bouncetest`：`bounced=5 (expected 5) stopped=1`，日志含 5 条 `[STEEL] ricochet` 与 1 条 `[STEEL] absorbed`（边界 (0,10) 与内部 (4,10) 来回弹射）→ PASS
- 4×4 全部 16 组 `--selftest` 坦克组合全部正常结算（exit=0），日志覆盖 `RAPID_FIRE`、`MIRROR_BARRIER`、`TIME_REWIND`、`[LASER] fire`、`[HIT] cause=LASER dmg=2`、`[BARRIER] reflect`、`[STEEL] ricochet`
- DeepSeek 端到端：`--model-selftest 25`（Striker vs Striker）3.63s 获胜，剩 2/4 格血；模型返回新的 `aim` 字段并边移动边开火；`--model-selftest 20 --blue-tank 3 --red-tank 2`（DeepSeek Prism vs RuleAI Bulwark）正常完成，模型释放过折射激光（2 格伤害）
- 截图：`docs/menu.png`、`docs/screenshot.png` 由程序内 `--menu-shot` / `--game-shot` 生成并裁剪到 1152×640

## 填入你自己的 DeepSeek API Key

> 仓库中**不包含任何真实密钥**。`config/model.json` 已被 `.gitignore` 忽略，只有模板 `config/model.example.json` 会提交。

### 方式一：配置文件（推荐）

1. 复制模板：把 `config/model.example.json` 复制一份并重命名为 `config/model.json`。
2. 打开 `config/model.json`，把 `"api_key"` 改成你自己的 DeepSeek 密钥：

```json
{
  "provider": "DeepSeek",
  "base_url": "https://api.deepseek.com/chat/completions",
  "model": "deepseek-flash",
  "api_key": "sk-xxxxxxxxxxxxxxxxxxxxxxxx",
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

3. 运行 `.\build\TankBattle.exe --model-info`，确认配置加载成功（密钥会脱敏显示，不会明文打印）。

### 方式二：环境变量

不想写进文件时，可以设置环境变量（优先级高于配置文件）：

```powershell
$env:DEEPSEEK_API_KEY = "sk-你的密钥"
```

### 注意

- **不要把密钥提交到 Git**：`config/model.json` 已在 `.gitignore` 中，不要执行 `git add -f`。
- 密钥来自 DeepSeek 开放平台（https://platform.deepseek.com/），没有密钥时仍可以正常游玩模式 1、2（玩家 / 规则 AI），只是模式 3～5 会自动降级为规则 AI。
- `base_url` 需为 **OpenAI 兼容** 的 `/chat/completions` 接口；如果只填域名或 `/v1`，程序会自动补全。
- 其他 OpenAI 兼容模型可改 `base_url` / `model`；若服务商不支持 `thinking` 或 `response_format`，把 `disable_thinking` / `json_mode` 设为 `false`。

## 构建与运行

环境：Windows + VS Code + MinGW-w64（GCC 8.1 及以上）+ Raylib 5.5。

### 准备 Raylib

构建脚本默认从 `TankBattle` 的**上一级目录**查找 Raylib：`..\third_party\raylib`（需要 `include\raylib.h`、`lib\libraylibdll.a`、`lib\raylib.dll`）。从 GitHub 下载 Raylib 5.5 的 `raylib-5.5_win64_mingw-w64.zip` 解压到该目录，或修改 `scripts/build.ps1` 里的 `$raylib` 路径指向你自己的 Raylib 位置；如果编译器不在 `E:\VSCode\mingw64\bin`，脚本会自动回退到 PATH 中的 `g++`。

### 方式一：VS Code

打开本文件夹，按 `Ctrl+Shift+B` 执行 `TankBattle: Build`，再在“终端 → 运行任务”里选择 `TankBattle: Run` 或 `TankBattle: Selftest`。

### 方式二：PowerShell

```powershell
# 编译（自动复制 raylib.dll 与 MinGW 运行时 DLL 到 build 目录）
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1

# 运行游戏（默认 mode 1：玩家 vs 规则 AI；正常启动先进入开始界面）
powershell -ExecutionPolicy Bypass -File .\scripts\run.ps1

# 直接以指定模式启动：1=玩家vs规则 2=规则vs规则 3=玩家vsDeepSeek 4=DeepSeekvs规则 5=DeepSeekvsDeepSeek
.\build\TankBattle.exe --mode 5

# 规则 AI 自测（可选坦克编号 1-4）
.\build\TankBattle.exe --selftest --blue-tank 2 --red-tank 3

# 反弹自测
.\build\TankBattle.exe --bouncetest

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
│   ├── Types.h          基础类型：Vec2、Direction、AiDecision（含 aimAngle）、PlayerInput、角度工具
│   ├── TankTypes.h/.cpp 四种坦克规格：名称、专属技能、血量格数、速度、射速、冷却
│   ├── Map.h/.cpp       网格地图、障碍布局（中心对称公平）、砖墙/基地查询
│   ├── Tank.h/.cpp      坦克状态：格子坐标、平滑移动、独立炮塔角度、技能状态、回溯历史采样
│   ├── Bullet.h/.cpp    360° 子弹结构与固定容量对象池、激光折线结构
│   ├── Tactics.h/.cpp   360° 方位角、LineOfSight 线段检测、最佳射击角、Dijkstra 路径建议
│   ├── AiController.h   AI 决策抽象接口（策略模式）
│   ├── RuleAi.h/.cpp    规则 AI：360° 视线射击 + 寻路 + 专属技能时机
│   ├── ModelConfig.h/.cpp 模型配置读取（JSON、环境变量、默认值）
│   ├── JsonUtil.h/.cpp  轻量 JSON 转义与字段提取（支持 \uXXXX）
│   ├── HttpClient.h/.cpp WinHTTP HTTPS POST 客户端
│   ├── ModelAi.h/.cpp   大模型 AI：状态快照（含方位/遮挡/角度）+ 异步请求 + JSON 解析 + 反射层
│   ├── BattleLogger.h/.cpp 战斗日志
│   ├── Game.h/.cpp      游戏主循环、模式与 AI 创建、子弹/钢墙/壁垒/激光碰撞、技能执行与胜负
│   ├── Renderer.h/.cpp  Raylib 渲染：四种坦克外形、格子血条、激光、壁垒、瞄准线、HUD
│   ├── Menu.h/.cpp      开始界面：模式与双方坦克选择
│   └── main.cpp         入口、输入处理（鼠标瞄准/右键技能）、模式切换、自测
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
2. **格子逻辑 + 360° 炮塔分离**：车身逻辑坐标是 `(cellX, cellY)` 并在相邻格中心插值；炮塔角度 `aimAngle`（弧度）独立存储，鼠标或 AI 每帧可更新，因此可以边移动边向任意角度开火。
3. **AI 与游戏解耦**：AI 返回 `AiDecision{hasMove, moveDir, hasAim, aimAngle, shoot, useSkill, reason}`，由 `Game` 统一校验冷却、活动直射弹、碰撞与技能可用性后执行。`RuleAi` 与 `ModelAi` 实现同一个 `IAiController`。
4. **反弹物理**：子弹用单位方向向量 `Bullet::dir` 存储；每 2.5px 检测所在格，撞钢墙时按“子弹相对格心的 dx/dy 大小”判断撞的是竖边还是横边，翻转对应速度分量并推出墙体，`bouncesLeft` 减 1，归零后再撞钢墙即吸收；四周边界钢墙同样处理（B 方案）。反弹后 `reflected=true`，不再占用直射弹名额，且可误伤任意坦克。
5. **壁垒反射**：`Bulwark` 开启 `MIRROR BARRIER` 后，敌方子弹进入其碰撞箱时以 `normal = normalize(bullet.pos - tank.pos)` 为法线做镜面反射 `d' = d - 2(d·n)n`，推出圆环外并把子弹归属权/阵营改为壁垒者。
6. **激光**：`TryFireLaser` 以 2px 步进沿瞄准方向推进最多 2600px，遇钢墙按同样法线规则反射（最多 5 次）并记录折点，遇砖块/基地/坦克/敌方壁垒即时结算伤害或停止；折线由 `LaserBeam` 保存 0.38s 用于发光淡出渲染。
7. **时间回溯**：`Tank::Update` 每 0.05s 记录当前格子与时间戳，保留约 2.25s；施放时取 `historyClock - 2.0` 之后的第一个当前可站立、未被敌占且不同于当前位置的采样点传送；找不到可用历史则不消耗冷却。
8. **大模型异步决策**：`ModelAi::Decide` 每帧非阻塞轮询 `shared_ptr<RequestState> + mutex`；HTTP 在 detached 线程中执行；流水线抓取快照；超时/非 200/非法 JSON 自动降级 RuleAi。
9. **反射层**：模型指令执行期间，若 `FindBestShotAngle` 找到清晰射线，则覆盖 `aim/shoot` 但保留 `move`，实现低延迟边移动边射击；前进方向是砖墙时自动瞄准砖块破墙；技能使用按类型护栏过滤。
10. **日志与自测**：所有关键事件带时间戳落盘；`--selftest` 可 16 组坦克组合无窗口跑完整局；`--bouncetest` 验证 5 次反弹；`--model-selftest` / `--model-duel` 可真实请求模型做端到端回归。

## 版本演进

- **v1 基础版**：C++17 + Raylib 的最小可玩坦克大战——25×19 网格地图、玩家 vs 规则 AI、车身移动与炮塔瞄准分离、普通子弹与可破坏砖墙、钢墙固定反弹、蓝红基地与胜负判定、无窗口自测。
- **v2 扩展版**：开始界面与鼠标选择模式/坦克；四辆可选坦克（不同血量、速度、射速）与主动技能；接入 DeepSeek 大模型 AI（WinHTTP + 异步请求 + 结构化 JSON 指令 + 超时降级规则 AI）；内部钢墙反弹与战斗日志。
- **v3 当前版**：每辆坦克固定绑定专属技能（速射 / 镜面壁垒 / 折射激光 / 时间回溯），外形与配色一一对应；360° 独立炮塔，移动中可瞄准开火；子弹在内部钢墙和地图四周边界均可反弹，最多 5 次，第 6 次被吸收；反弹弹不再占用直射弹名额但可误伤；血量改为格子显示（普通弹 1 格、激光 2 格）；规则 AI 与 DeepSeek 协议同步支持 `aim` 角度和技能指令。

## 已知限制与下一步

- 当前只实测了 DeepSeek（`deepseek-flash`）官方接口；配置结构兼容其他 OpenAI 兼容模型，但未逐一验证。
- 规则 AI 是零延迟 360° 精确瞄准，整体强度较高；DeepSeek 在 Striker 对局中已能战胜规则 AI，但受网络延迟、模型质量与坦克克制影响，并非每局都占优（例如 DeepSeek 操作 4 格血 Prism 对 6 格血 Bulwark 的一局中落败）。演示时建议体验 `3`（玩家 vs DeepSeek）或 `5`（DeepSeek vs DeepSeek），也可多试不同坦克组合。
- 当前 AI 对钢墙反弹弹道的利用仍偏保守（主要靠规则/反射层直射，未做多反弹预判）；可扩展为带反弹路径搜索的 AI、技能时机强化学习或蒙特卡洛推演。
- 可扩展方向：多厂商模型同台、决策耗时/胜率统计、战斗回放、更多地图与坦克类型。
- 如需迁移到 Unity/C#：保留 AI 决策接口、360° 状态协议、日志模块，用 MonoBehaviour / UnityWebRequest / ObjectPool 替换渲染、HTTP 与内存管理部分。