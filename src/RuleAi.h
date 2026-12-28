#pragma once

#include "AiController.h"

namespace tb {

class Game;
class Map;
struct Tank;

// 基于规则的 AI：
// 1. 若与目标同排/同列且中间没有钢墙/基地阻挡，则转向并开火（砖墙可被打穿）；
// 2. 否则在网格上用 Dijkstra 寻路（空地代价 1、砖墙代价 6、钢墙/基地不可通行）；
// 3. 若路径下一格是砖墙，则朝砖墙开火破墙；
// 4. 目标优先敌方坦克，坦克被毁后转向敌方基地。
class RuleAi : public IAiController {
public:
    explicit RuleAi(std::string name);

    AiDecision Decide(const Game& game, int selfId, float dt) override;
    const std::string& Name() const override { return name_; }
    void Reset() override;

private:
    bool TryLineAttack(const Tank& self, int targetX, int targetY,
                       const Map& map, AiDecision& out, const char* targetName) const;

    std::string name_;
};

} // namespace tb