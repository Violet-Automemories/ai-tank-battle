# 面试可能追问的问题与回答要点

## 1. 为什么坦克用格子坐标 + 插值移动？

- 逻辑上坦克始终位于某个格子的中心，转向、寻路、碰撞都可以用整数网格完成，不会出现卡在墙角、斜向穿墙的问题。
- 表现上移动过程在相邻两格中心间按 `moveT` 从 0 到 1 插值，所以画面是平滑的。
- 转向只在静止时生效，移动中不能改方向，这样状态机简单且可预测。

## 2. 子弹为什么不会穿墙？

- 每帧子弹位移 = `speed * dt`，单帧可能超过 1 个格子。
- 代码把位移拆成不超过 3px 的小步，每一步都检查所在格子和坦克碰撞，命中就立刻失活，因此不会跳过砖墙。

## 3. 子弹对象池怎么做的？

- `BulletPool` 内部是 `std::array<Bullet, 64>`。
- `Spawn` 线性查找第一个 `active == false` 的槽位，重置字段后返回指针；池满返回 `nullptr`，不会扩容。
- 每辆坦克最多同时存在 2 发自己的子弹，用 `ActiveCountForOwner` 限制射速节奏。

## 4. 规则 AI 是怎么决策的？

`RuleAi::Decide` 顺序：
1. 与敌方坦克同排/同列，且中间没有钢墙或基地阻挡 → 转向并开火（砖墙可以打穿）。
2. 否则与敌方基地同排/同列且可直射 → 攻击基地。
3. 否则 Dijkstra 寻路到敌方坦克（敌方坦克被毁则到敌方基地相邻格）。空地代价 1、砖墙代价 6、钢墙/基地不可通行。
4. 路径下一格是砖墙 → 面朝砖墙开火；否则朝下一格移动。
5. 无可达路径时原地开火尝试破墙。

## 5. 为什么用策略模式 / IAiController 接口？

- 游戏逻辑不应该依赖具体是规则还是大模型。
- AI 每帧返回统一结构 `AiDecision{hasMove, moveDir, shoot, reason, source}`，`Game` 负责校验与执行。
- `RuleAi` 与 `ModelAi` 实现同一个 `Decide()`；`Game::MakeAi` 根据模式和配置选择实例，游戏主循环与渲染完全不用改。

## 6. 大模型 AI 是怎么接的？

- 配置：`config/model.json`（provider、base_url、model、api_key、timeout_ms、action_ms 等），支持 `DEEPSEEK_API_KEY` 环境变量覆盖；密钥文件已加入 `.gitignore`。
- 请求：`ModelAi::BuildUserPrompt` 把战场序列化成文本：时间、己方/敌方坦克的格子坐标/朝向/移动状态/血量/装填、双方基地、相邻格、四向射线扫描（子弹会先打中什么）、在途子弹、25×19 ASCII 地图，以及战术提示（是否能打中敌方、是否被敌方锁定）。
- HTTP：`HttpPostJson` 用 WinHTTP 的 `WinHttpOpen → WinHttpConnect → WinHttpOpenRequest(POST, FLAG_SECURE) → WinHttpSendRequest → WinHttpReceiveResponse → WinHttpReadData`，设置连接/发送/接收超时，读取状态码与响应体。
- 响应解析：先取 `choices[0].message.content`，再从 content 里取 `move` / `shoot` / `reason`；`move` 做白名单校验，非法值直接判失败。
- 执行：模型指令只转成 `AiDecision`，射击冷却、活动子弹上限、地图碰撞仍由 `Game` 校验，AI 无法绕过游戏规则。

## 7. 模型请求是同步的还是异步的？怎么不卡主循环？

- 异步。`ModelAi::Decide` 每帧只做几件轻量事：检查在途请求是否完成（加锁读共享状态）、更新计时器、返回当前指令或降级决策。
- 真正耗时的 `HttpPostJson` 在 `std::thread(...).detach()` 的后台线程里执行，配置和请求体按值捕获；结果写入 `shared_ptr<RequestState>`（内含 `mutex`、`done`、`ok`、`content`、`error`）。
- 因为 `RequestState` 由 `shared_ptr` 管理，即使切换模式/重开导致 `ModelAi` 析构，在途线程仍然安全地写自己那份共享状态，不会悬空指针。
- `std::thread` 依赖 `libwinpthread-1.dll`，构建脚本会把运行时 DLL 一并复制到 `build` 目录。

## 8. 网络有延迟，怎么避免坦克一直执行过期指令？

- 每个模型决策有执行窗口 `action_ms`（默认 450ms），倒计时结束后若新回复未到，就返回 `hasMove=false, shoot=false` 的等待动作，HUD 原因后显示 `(thinking)`。
- 流水线：指令生效后延迟 `request_delay_ms`（默认 120ms）抓取下一张快照并发请求，让网络 RTT 与当前指令执行重叠。
- 同一时刻只允许一个在途请求；失败后间隔 1.5s 再重试，期间降级到 `RuleAi` 继续战斗。
- 这套机制让 600ms 左右的 DeepSeek 延迟下模型 AI 仍能持续移动、转向和开火；DeepSeek vs DeepSeek 的端到端自测和 GUI 对局均已跑通。

## 9. 模型输出不合法 / 超时 / 401 怎么办？

- 用 `response_format={"type":"json_object"}` 约束输出；仍然自己解析 JSON，不信任格式。
- 超时由 WinHTTP 的 `WinHttpSetTimeouts` 控制（默认 8000ms），非 200 会提取 API 的 `error.message`（脱敏/截断后）显示。
- 解析失败、HTTP 错误、超时都会把错误写入 `lastError_`，并设置 `hasActive_=false`，下一帧起 `Decide` 直接调用内置 `RuleAi` 返回决策，reason 以 `Fallback(RuleAI): ...` 开头，HUD 和日志都能看到原因。
- `reason` 会清洗成 ASCII（Raylib 默认字体不支持中文），避免显示乱码。

## 10. DeepSeek 接入时遇到的两个坑

- **推理 token 挤占输出**：最初用 `max_tokens=100`，返回的 `content` 只有 `{"`。看 `usage.completion_tokens_details.reasoning_tokens=98` 才发现模型在输出前先花了思考 token；设置 `"thinking":{"type":"disabled"}` 并把 `max_tokens` 提到 200 后，延迟从约 1.3s 降到约 0.6s，JSON 完整输出。
- **没有用 SDK，JSON 解析要自己写**：`JsonUtil` 实现了字符串转义、`\uXXXX` 解码（含代理对）与字段定位；配置读取和 API 响应解析共用，避免引入额外依赖。

## 11. 工程环境上踩过什么坑？

- **Raylib 静态库链接失败**：本机 GCC 8.1 是 msvcrt 运行时，Raylib 5.5 官方 MinGW 静态库基于 UCRT，直接静态链接报 `__imp__wassert`，加 `-lucrtbase` 能链接但启动 `0xC0000005` 崩溃；最终改用 `raylib.dll` 动态链接（`-lraylibdll`）解决。
- **运行时 DLL**：用上 `std::thread` 后 exe 依赖 `libwinpthread-1.dll`、`libstdc++-6.dll`、`libgcc_s_seh-1.dll`，构建脚本自动复制到 `build`，保证双击 exe 也能运行。
- **PowerShell 5.1 编码问题**：构建脚本里的 UTF-8 无 BOM 中文注释被按 GBK 解析，末尾字符吞掉换行，导致下一行赋值语句变成注释内容、变量为空；把脚本注释改为纯 ASCII 后解决。这是一个很好的“看似玄学、实际是编码问题”的排查案例。

## 12. 游戏循环与帧率有关的问题怎么处理？

- Raylib 设 `SetTargetFPS(60)`，但逻辑不依赖固定帧率，全部按 `dt` 计算。
- `Game::Step` 把 `dt` 限制在 0.05s 以内，防止窗口拖动/卡顿后坦克瞬移或子弹穿透。
- 无窗口自测使用固定步长 `1/60s`，保证测试可重复；模型自测则按真实时钟步进并 `sleep 16ms`，让游戏时间与真实 HTTP 延迟匹配。

## 13. 目前项目有什么不足 / 下一步怎么改？

- 只实测了 DeepSeek 官方接口，未验证其他厂商模型；配置结构已按 OpenAI 兼容接口设计，可扩展多实例让不同模型同台对战。
- 规则 AI 零延迟完美瞄准，模型 AI 受网络延迟与无精确弹道建模影响，`DeepSeek vs RuleAI` 通常下风；可考虑让模型输出短期计划或加战术约束，也可只把它定位为“LLM 实时博弈 Demo”。
- 可加入每回合决策耗时、token 消耗、命中率、胜率统计与战斗回放，便于做提示词/状态压缩的对比实验。
- 如果迁到 Unity/C#：保留 AI 决策接口、状态快照格式与日志设计，用 `MonoBehaviour`、`Rigidbody2D`/碰撞体、`UnityWebRequest` 协程和 `ObjectPool` 替换对应模块。