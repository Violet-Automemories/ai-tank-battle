#pragma once

#include "Types.h"
#include <string>

namespace tb {

class Game;

// AI 决策抽象接口。
// 现在由 RuleAi 实现；后续接入大模型时新增 ModelAi 实现同一接口即可，
// 游戏主循环不需要任何修改（策略模式）。
class IAiController {
public:
    virtual ~IAiController() = default;

    // 每帧调用：根据当前战场状态和已经过的时间返回一个决策意图
    virtual AiDecision Decide(const Game& game, int selfId, float dt) = 0;

    // 决策来源名称，用于 HUD 显示和日志
    virtual const std::string& Name() const = 0;

    // 新开一局时清空内部缓存
    virtual void Reset() = 0;
};

} // namespace tb