#pragma once

#include "AiController.h"

namespace tb {

class Game;

// 基于规则的 AI（v3：360° 独立瞄准，可移动中开火）：
// 1. 用 LineOfSight 找可直接命中的目标（优先敌方基地，其次敌方坦克），
//    找到后只设置炮塔瞄准角度并开火，不要求车体转向；
// 2. 否则用 Dijkstra 寻路（空地 1、砖墙 6、钢墙/基地不可通行），
//    在敌方坦克与敌方基地之间选更近的目标；
// 3. 下一格是砖墙时，炮塔指向砖墙中心一边移动/一边破墙；
// 4. 四辆坦克各自在自己专属技能的合适时机释放技能。
class RuleAi : public IAiController {
public:
    explicit RuleAi(std::string name);

    AiDecision Decide(const Game& game, int selfId, float dt) override;
    const std::string& Name() const override { return name_; }
    void Reset() override;

private:
    std::string name_;
};

} // namespace tb