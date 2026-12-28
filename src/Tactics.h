#pragma once

#include "Types.h"

namespace tb {

class Game;

// 一条射线（坦克当前所在格出发，沿某个方向）首先会命中的东西
enum class RayKind {
    Clear = 0,   // 一直通到地图边缘
    Brick,       // 砖墙（会被一发子弹打掉）
    Steel,       // 钢墙（内部钢墙反弹普通子弹，边界钢墙只吸收；穿甲弹可击穿内层钢墙）
    EnemyTank,
    EnemyBase,
    OwnBase
};

struct RayHit {
    RayKind kind = RayKind::Clear;
    int distance = 0;   // 距离目标的格数
};

// 从 shooterId 所在格朝 d 方向扫描，返回第一件会被命中的对象
RayHit TraceRay(const Game& game, int shooterId, Direction d);

// 最短路径建议（Dijkstra：空地 1，砖墙 6，钢墙/基地不可通行）
struct PathAdvice {
    bool reachable = false;
    int steps = 0;             // 路径总代价（含破砖代价）
    bool nextIsBrick = false;  // 第一步是否要打砖墙
    Direction firstDir = Direction::Up;
};

// 计算从 selfId 到目标格的最短路径第一步。
// stopAdjacent=true 时以“停在目标相邻格”为终点（用于攻击敌方基地）。
PathAdvice ComputePathAdvice(const Game& game, int selfId, int targetX, int targetY,
                             bool stopAdjacent);

} // namespace tb