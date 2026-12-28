# 面试可能追问的问题与回答要点（v3）

## 1. 为什么坦克用格子坐标 + 插值移动？

- 逻辑上坦克始终位于某个格子的中心，碰撞、寻路、回溯历史都能用整数网格完成，不会出现卡在墙角、斜向穿墙的问题。
- 表现上移动过程在相邻两格中心间按 `moveT` 从 0 到 1 插值，所以画面是平滑的。
- 车身移动仍按四向网格；但炮塔瞄准角度 `aimAngle` 独立保存，可以任意 360° 指向，因此“车怎么走”和“炮往哪打”互不冲突。

## 2. 子弹为什么不会穿墙？钢墙反弹（B 方案）怎么实现？

- 每帧子弹位移 = `speed * dt`，单帧可能超过 1 个格子；代码把位移拆成不超过 2.5px 的小步，每步检查所在格子和坦克碰撞，命中立刻结算。
- 子弹保存单位方向向量 `dir`（360°）。进入钢墙格后计算 `dx,dy = bullet.pos - 格心`：`|dx|>|dy|` 说明撞到左右竖边，翻转 `dir.x` 并推出到格子左/右外侧；否则撞到上下横边，翻转 `dir.y` 并推出到上/下外侧。
- 内部钢墙和四周边界钢墙都走同一套逻辑（B 方案），`bouncesLeft` 初始 5，每次反弹减 1；减到 0 后再撞钢墙就吸收消失。这样子弹不会飞出边界，也不会在边界被直接丢弃。
- 反弹后 `reflected=true`：可误伤任何坦克（包括发射者），且不再占用直射弹名额（`ActiveDirectCountForOwner`），防止速射后被自己的反弹弹卡死开火。

## 3. 四辆坦克的技能是怎么设计的？只用 C++ 怎么组织？

- `TankTypes.h/.cpp` 用 `TankSpec` 表驱动固定属性：名称、专属技能名/描述、血量格数、速度、射速、同时直射弹上限、冷却、持续时间；`TankType` 枚举只有 4 个值，每辆坦克固定一个技能，游戏界面不会让玩家从技能池里任选。
- Striker：`RAPID FIRE` 设置 `skillActiveTimer=2.5`，`CurrentFireInterval()` 变快、`CurrentMaxActiveBullets()` 升到 4，冷却 12s。
- Bulwark：`MIRROR BARRIER` 设置 3s 计时，`HasBarrier()` 为真时在子弹碰撞里按圆法线做镜面反射，冷却 15s。
- Prism：`REFRACT LASER` 是瞬发技能，调用 `TryFireLaser` 用 2px 步进射线检测，遇钢墙最多反射 5 次，伤害 2 格；被敌方壁垒挡住；冷却 10s。
- Chrono：`TIME REWIND` 在 `Tank::Update` 中每 0.05s 记录格子位置，保留约 2.25s；施放时从 `historyClock-2.0` 起找第一个可站立、未被敌占且不同于当前位置的采样点传送；没有有效历史则不消耗冷却。
- 血条用“格子”表示：`DrawPips` 按 `maxHp` 画 N 个小格，亮的数量等于当前 `hp`；普通子弹 `damage=1`，激光 `damage=2`。

## 4. 子弹对象池与“反弹不占名额”？

- `BulletPool` 内部是 `std::array<Bullet, 64>`；`Spawn` 查找第一个 `active==false` 的槽位，重置字段后返回指针；池满返回 `nullptr`。
- `ActiveDirectCountForOwner(ownerId)` 只统计 `active && ownerId==owner && !reflected` 的子弹，`TryFire` 与模型提示词都用这个数量限制同时直射弹；`ActiveCountForOwner` 仍保留用于统计所有归属该坦克的子弹（壁垒反射后归属会改变）。
- 激光不进入 `BulletPool`，而是生成 `LaserBeam` 折线（起点+最多 5 个反射点+终点）用于 0.38s 淡出渲染；伤害在发射瞬间已经结算。

## 5. 规则 AI 是怎么决策的？

`RuleAi::Decide` 顺序（v3）：
1. `FindBestShotAngle` 用 `CheckLineOfSight` 检查 360° 到敌方基地（优先，直接获胜）与敌方坦克的直线可见性；命中时设置 `hasAim=true`、`aimAngle`、`shoot=true`、`hasMove=false`，不需要车体转向。
2. 否则用 `ComputePathAdvice` 分别求到敌方坦克与敌方基地相邻格的最短路径，选代价更小者；Dijkstra 中空地代价 1、砖墙代价 6、钢墙/基地不可通行。
3. 沿路径移动时，若下一格是砖墙则炮塔指向砖墙中心并 `shoot=true` 破墙；否则炮塔朝移动方向待命。
4. 无路可达时朝敌人/基地方向持续开火尝试打穿砖墙。
5. `finish` 按坦克类型释放技能：Striker 有射界或近身；Bulwark 有射界/近身/残血；Prism 有清晰射界；Chrono 残血。
6. 修复了旧版 `ComputePathAdvice` 零步相邻的 bug：当已在目标相邻格（`reached == self`）时直接返回 `reachable=true, steps=0`，不再错误地回溯失败。

## 6. 为什么用策略模式 / IAiController 接口？

- 游戏逻辑不应该依赖具体是规则还是大模型。
- AI 每帧返回统一结构 `AiDecision{hasMove, moveDir, hasAim, aimAngle, shoot, useSkill, reason, source}`，`Game` 负责校验与执行。
- `RuleAi` 与 `ModelAi` 实现同一个 `Decide()`；`Game::MakeAi` 根据模式和配置选择实例。
- 对比 v2，`AiDecision` 新增独立 `aimAngle` 并在 `SameAction` 中带角度容差比较；`BattleLogger::LogDecision` 也记录 `aim=度数` 方便复盘。

## 7. 大模型 AI 是怎么接的？

- 配置：`config/model.json`（provider、base_url、model、api_key、timeout_ms、action_ms 等），支持 `DEEPSEEK_API_KEY` 环境变量覆盖；密钥文件已加入 `.gitignore`。
- 请求：`ModelAi::BuildUserPrompt` 把战场序列化成文本：时间、己方/敌方坦克类型/坐标/炮塔角度/血量格数/技能状态/移动与装填、双方基地、相邻格、`TARGETING`（对敌方坦克/基地的方位角、距离、`LineOfSight` 遮挡报告）、到敌方坦克/基地的路径建议与当前最佳指令建议、在途子弹（角度/剩余反弹次数/是否已反弹）、25×19 ASCII 地图。
- 系统提示词给出 JSON 协议 `{"move","aim","shoot","skill","reason"}`，解释 0=右、90=下、180=左、270=上的角度约定，以及四种固定技能、钢墙 5 次反弹、反弹误伤、格子血量规则。
- HTTP：`HttpPostJson` 用 WinHTTP 的 `WinHttpOpen → WinHttpConnect → WinHttpOpenRequest(POST, FLAG_SECURE) → WinHttpSendRequest → WinHttpReceiveResponse → WinHttpReadData`，设置连接/发送/接收超时，读取状态码与响应体。
- 响应解析：先取 `choices[0].message.content`，再提取 `move` / `aim` / `shoot` / `skill` / `reason`；`move` 做白名单校验；`aim` 同时兼容数字字段和数字字符串（失败则 `hasAim=false`，不视为错误）。
- 执行：模型指令只转成 `AiDecision`，射击冷却、直射弹上限、地图碰撞、技能冷却仍由 `Game` 校验。

## 8. 模型请求是同步的还是异步的？怎么不卡主循环？

- 异步。`ModelAi::Decide` 每帧只做轻量工作：检查在途请求（加锁读共享状态）、更新计时器、发下一次请求、返回当前指令或降级决策。
- 真正耗时的 `HttpPostJson` 在 `std::thread(...).detach()` 后台线程执行，配置和请求体按值捕获；结果写入 `shared_ptr<RequestState>`（内含 `mutex`、`done`、`ok`、`content`、`error`）。
- 因为 `RequestState` 由 `shared_ptr` 管理，切换模式/重开导致 `ModelAi` 析构时在途线程仍只写自己那份共享状态，不会悬空。
- `std::thread` 依赖 `libwinpthread-1.dll`，构建脚本会把运行时 DLL 一并复制到 `build` 目录。

## 9. 网络延迟下如何让模型不“挨打不还手”？

- 每个模型决策有执行窗口 `action_ms`（默认 450ms），到期后若新回复未到，返回的 out.reason 追加 `[executor]`，执行层仍持续按当前指令与反射层行动，不会原地僵住。
- 流水线：指令生效后延迟 `request_delay_ms`（默认 120ms）抓取下一张快照并发请求，让 RTT 与当前指令执行重叠；同一时刻只允许一个在途请求；失败后间隔 1.5s 再重试，期间降级 RuleAi。
- 反射层：在模型指令执行期间，每帧调用 `FindBestShotAngle` 找 360° 清晰射线；找到后设置 `hasAim/aimAngle/shoot=true`，**保留模型给的 `hasMove/moveDir`**，所以模型下“向右移动”时可以在移动中自动瞄着敌人开火。
- 若模型想往某方向移动且前方是砖墙，反射层自动把炮塔角度指向砖墙中心并开火（`[reflex aim brick]`）。
- 技能护栏：模型可以决定放技能，但执行层按类型过滤：Striker 要有射界或距敌 ≤6 格；Bulwark 还要包含残血；Prism 必须有清晰射界；Chrono 必须敌存活且残血。

## 10. 模型输出不合法 / 超时 / 401 怎么办？

- 用 `response_format={"type":"json_object"}` 约束输出；仍然自己解析 JSON，不信任格式。
- 超时由 WinHTTP 的 `WinHttpSetTimeouts` 控制（默认 8000ms），非 200 提取 API 的 `error.message`（清洗/截断后）显示。
- 解析失败、HTTP 错误、超时都会写入 `lastError_`、`hasActive_=false`，`Decide` 直接调用内置 `RuleAi`，reason 以 `Fallback(RuleAI): ...` 开头。
- `reason` 会清洗成 ASCII（Raylib 默认字体不支持中文），避免显示乱码。

## 11. 反射层会不会覆盖模型的“技能”决策？

- 不会无条件覆盖。反射层命中清晰射线时只在技能 READY 时考虑把 `useSkill` 置真：Striker/Bulwark/Prism 有射界即可，Chrono 需残血；否则保留模型原值。
- 没有清晰射线时保留模型的 `useSkill`，再经过类型护栏校验；`Game::TryUseSkill` 的冷却、存活、历史有效性仍是最终裁判。
- Prism 施放激光成功的那一帧，`Game::Step` 用 `castSkill && type==Prism` 跳过普通 `TryFire`，让激光真正替代普通射击，而不是一帧同时喷出激光+子弹。

## 12. 工程环境与测试上踩过什么坑？

- **Raylib 静态库链接失败**：GCC 8.1 msvcrt + Raylib 5.5 UCRT 静态库崩溃，改用 `raylib.dll` 动态链接解决；构建脚本自动复制运行时 DLL。
- **PowerShell 5.1 编码**：脚本中文注释无 BOM 被按 GBK 解析吞换行，脚本保持纯 ASCII。
- **自测覆盖**：`--bouncetest` 验证边界+内部钢墙 5 次弹射后吸收；`--selftest` 枚举 4×4 全部 16 组坦克组合验证结算；日志断言覆盖 `[STEEL] ricochet`、`[BARRIER] reflect`、`[LASER] fire`、`[HIT] cause=LASER dmg=2`、`RAPID_FIRE`、`MIRROR_BARRIER`、`TIME_REWIND`。
- **截图 DPI**：系统 125% 缩放下 Raylib 截图为 1440×800，窗口内容在左上 1152×640，发布前裁剪保存。

## 13. 目前项目有什么不足 / 下一步怎么改？

- 只实测了 DeepSeek 官方接口，未验证其他厂商模型；配置结构已按 OpenAI 兼容接口设计。
- 规则 AI 零延迟完美瞄准，整体强度高；DeepSeek 在 Striker 对局中已经能战胜规则 AI，但受网络延迟与坦克克制影响并非每局占优（Prism 对 Bulwark 的一局中落败）。
- 当前 AI 尚未做多反弹路径预判（不会主动计算借钢墙/壁垒折射的击杀路线）；下一步可做反弹射击搜索、技能时机评估、更多地图/坦克类型、每回合耗时与胜率统计、战斗回放。
- 如果迁到 Unity/C#：保留 AI 决策接口、360° 状态协议与日志设计，用 MonoBehaviour、UnityWebRequest 协程和 ObjectPool 替换对应模块。