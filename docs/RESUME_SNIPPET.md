# 简历项目描述（按真实完成度写）

## 项目名称

**AI 坦克大战（C++17 / Raylib / DeepSeek）— 个人项目**

## 可直接使用的简历条目

- 使用 C++17 与 Raylib 从零实现 2D 俯视角坦克大战，包含 60FPS 游戏主循环、25×19 网格地图、坦克转向与格间平滑移动、射击冷却、子弹碰撞、砖墙可破坏、钢墙阻挡、基地与血量胜负判定。
- 设计 `IAiController` 策略接口解耦决策与执行：AI 只输出结构化动作意图（移动方向、是否开火、原因），由游戏层统一校验冷却、子弹数量与碰撞；在同一接口下实现了规则 AI 与 DeepSeek 大模型 AI，游戏主循环无需改动。
- 基于 **WinHTTP** 以 HTTPS POST 接入 DeepSeek（OpenAI 兼容 `/chat/completions`）接口，不依赖第三方 HTTP/JSON 库；自行实现轻量 JSON 转义与字段解析（含 `\uXXXX` 转义），并用 `response_format=json_object` 约束模型输出结构化指令。
- 设计**异步非阻塞 AI 决策管线**：模型请求在后台线程执行，通过 `shared_ptr` + `mutex` 将结果回传主循环；采用“指令执行窗口 + 延迟抓取下一张快照”的流水线方式重叠网络 RTT 与动作执行，避免模型延迟阻塞渲染与物理更新。
- 将战场状态压缩为文本快照（双方状态、基地、在途子弹、相邻格、四向射线扫描与 25×19 地图），并加入战术提示（当前朝向、是否可命中敌方/是否被敌方锁定）；模型返回的非法动作会被白名单校验，HTTP 超时、非 200 或非法 JSON 自动降级到规则 AI 并写入日志。
- 实现基于视线判定与 Dijkstra 网格寻路的规则 AI（空地代价 1、砖墙代价 6），并用固定 64 槽位子弹对象池、3px 分步碰撞检测解决高速子弹穿墙问题；提供带时间戳的战斗日志与 3 个无窗口自测入口（规则对战、模型 vs 规则、模型 vs 模型）。
- 支持 5 种模式：玩家 vs 规则 AI、规则 AI vs 规则 AI、玩家 vs DeepSeek、DeepSeek vs 规则 AI、DeepSeek vs DeepSeek。

> 说明：DeepSeek 接入已在 Windows 环境真实调用验证；`README.md` 的截图来自实际运行的 DeepSeek vs DeepSeek 对局。

## 面试 30 秒口述版

> 这是我用 C++17 和 Raylib 写的一个 AI 坦克大战。游戏本体做了网格地图、格子间平滑移动、子弹对象池、砖墙/钢墙/基地碰撞，以及基于视线和 Dijkstra 寻路的规则 AI。后来我抽出 `IAiController` 接口，把 DeepSeek 接进来：每 0.45 秒左右抓一张战场快照——包括地图、双方状态、四向射线扫描——通过 WinHTTP 异步请求模型，让它返回 JSON 指令移动/开火/原因。HTTP 放在后台线程，主循环只轮询结果，所以网络慢不会卡游戏；超时、401、JSON 不合法都会自动退回规则 AI。现在支持玩家打模型、模型打模型等 5 种模式，还可以用 `--model-duel` 无窗口跑真实模型对战。

## 面试可展开的“问题与解决”

1. **模型响应慢，直接同步调用会卡死 60FPS**：把请求放到 detached 线程，结果用 `shared_ptr<RequestState>` + `mutex` 回传，主循环每帧只做非阻塞轮询；同时同一 AI 只允许一个在途请求。
2. **网络延迟导致决策过期/坦克过冲**：每条指令只执行 `action_ms`（默认 450ms），到期后原地等待新指令；指令生效后延迟 `request_delay_ms` 抓取下一张快照，让 RTT 与动作执行重叠；新指令到来前不会一直沿用旧动作。
3. **推理模型把 token 花在思考上导致 JSON 截断**：最初 `max_tokens=100` 时返回的 content 只有 `{"`，检查 `usage` 发现 `reasoning_tokens` 占满预算；设置 `thinking={"type":"disabled"}` 关闭思考并调整 `max_tokens`，延迟从约 1.3s 降到约 0.6s，输出稳定。
4. **模型输出格式不可靠**：用 `response_format=json_object`，再自己写白名单校验与 ASCII 清洗（Raylib 默认字体不支持中文）；失败时不崩溃，降级 `RuleAi` 并在 HUD 显示错误。
5. **工程环境问题**：GCC 8.1（msvcrt）+ Raylib 5.5 官方 MinGW 库（UCRT）静态链接崩溃，改用 `raylib.dll` 动态链接；构建脚本补齐 `libgcc_s_seh-1.dll`、`libstdc++-6.dll`、`libwinpthread-1.dll`；Windows PowerShell 5.1 读取无 BOM UTF-8 中文注释会吞换行，构建脚本保持纯 ASCII。

## 注意

- 简历上**不要写** Unity / C# / Lua 开发经验（本项目没有使用 Unity；如要投 U3D 岗，这是 C++ 客户端与 AI 接入的佐证，不是 Unity 项目）。
- 不要写“接入多家模型同台对战”：目前只实测了 DeepSeek 官方接口；代码结构可配置其他 OpenAI 兼容模型，但没有逐一验证。
- 不要把“模型战胜规则 AI”写进简历：规则 AI 零延迟精确瞄准，`DeepSeek vs RuleAI` 中模型通常下风；真实亮点是**模型能通过异步管线实时驱动坦克并对战**（DeepSeek vs DeepSeek 可稳定打完一局）。