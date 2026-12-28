#include "RuleAi.h"
#include "Game.h"
#include "Tactics.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <queue>
#include <string>
#include <vector>

namespace tb {

namespace {

constexpr int INF = 1000000000;
constexpr int BRICK_COST = 6;

struct OpenNode {
    int cost;
    int x;
    int y;
};

struct OpenCmp {
    bool operator()(const OpenNode& a, const OpenNode& b) const {
        return a.cost > b.cost;
    }
};

bool IsAdjacent(int x1, int y1, int x2, int y2) {
    return std::abs(x1 - x2) + std::abs(y1 - y2) == 1;
}

Direction StepDirection(int fx, int fy, int tx, int ty) {
    if (tx > fx) return Direction::Right;
    if (tx < fx) return Direction::Left;
    if (ty > fy) return Direction::Down;
    return Direction::Up;
}

} // namespace

RuleAi::RuleAi(std::string name) : name_(std::move(name)) {}

void RuleAi::Reset() {}

bool RuleAi::TryLineAttack(const Tank& self, int targetX, int targetY,
                           const Map& map, AiDecision& out,
                           const char* targetName) const {
    int dx = targetX - self.cellX;
    int dy = targetY - self.cellY;
    if (dx != 0 && dy != 0) return false;
    if (dx == 0 && dy == 0) {
        out.hasMove = false;
        out.shoot = !self.moving;
        out.source = name_;
        out.reason = std::string("In contact with ") + targetName + ": fire";
        return true;
    }

    Direction d;
    if (dx > 0) d = Direction::Right;
    else if (dx < 0) d = Direction::Left;
    else if (dy > 0) d = Direction::Down;
    else d = Direction::Up;

    int sx = DirDx(d);
    int sy = DirDy(d);
    int cx = self.cellX + sx;
    int cy = self.cellY + sy;

    while (cx != targetX || cy != targetY) {
        Tile t = map.Get(cx, cy);
        // 钢墙和基地会挡住子弹，此时不能直线射击（尤其不能打自己的基地）
        if (t == Tile::Steel || t == Tile::BaseBlue || t == Tile::BaseRed) {
            return false;
        }
        cx += sx;
        cy += sy;
    }

    out.hasMove = true;
    out.moveDir = d;
    out.shoot = !self.moving;   // 移动过程中不能转向，等到达格子中心后再开火
    out.source = name_;
    out.reason = std::string("LOS ") + targetName + ": face & fire";
    return true;
}

AiDecision RuleAi::Decide(const Game& game, int selfId, float /*dt*/) {
    AiDecision out;
    out.source = name_;

    const Tank& self = game.GetTank(selfId);
    const Tank& enemy = game.GetTank(1 - selfId);
    const Map& map = game.GetMap();

    if (!self.alive) {
        out.reason = "Tank destroyed";
        return out;
    }

    const Direction allDirs[4] = {Direction::Up, Direction::Right,
                                  Direction::Down, Direction::Left};
    bool canHitTankNow = false;
    bool canHitBaseNow = false;
    for (Direction d : allDirs) {
        RayHit h = TraceRay(game, selfId, d);
        if (h.kind == RayKind::EnemyTank) canHitTankNow = true;
        if (h.kind == RayKind::EnemyBase) canHitBaseNow = true;
    }
    const int enemyDist = std::abs(enemy.cellX - self.cellX) + std::abs(enemy.cellY - self.cellY);

    // 规则 AI 的技能释放策略：交火或残血时使用，保持简单稳定
    auto finish = [&](AiDecision d) -> AiDecision {
        if (self.skillCooldown > 0.0f) return d;
        const bool inCombat = enemy.alive && (canHitTankNow || enemyDist <= 5);
        const bool lowHp = self.hp * 2 <= self.maxHp;
        switch (self.type) {
            case TankType::Striker:
                if (inCombat) d.useSkill = true;
                break;
            case TankType::Guardian:
                if (inCombat || lowHp) d.useSkill = true;
                break;
            case TankType::Scout:
                if (enemy.alive && !self.moving && enemyDist >= 2 && enemyDist <= 10) {
                    d.useSkill = true;
                    d.hasMove = false;   // 冲刺会替代普通移动，避免额外多走一格
                }
                break;
            case TankType::Artillery:
                if (canHitTankNow || canHitBaseNow) d.useSkill = true;
                break;
            default:
                break;
        }
        return d;
    };

    // ---------- 1. 能直射敌方坦克就先开火 ----------
    if (enemy.alive &&
        TryLineAttack(self, enemy.cellX, enemy.cellY, map, out, "enemy tank")) {
        return finish(out);
    }

    // ---------- 2. 否则看能否直射敌方基地 ----------
    int enemyBaseX = 0;
    int enemyBaseY = 0;
    game.GetBaseCell(enemy.team, enemyBaseX, enemyBaseY);
    if (game.IsBaseAlive(enemy.team) &&
        TryLineAttack(self, enemyBaseX, enemyBaseY, map, out, "enemy base")) {
        return finish(out);
    }

    // ---------- 3. 选择寻路目标 ----------
    int targetX = enemy.cellX;
    int targetY = enemy.cellY;
    bool targetIsBase = false;
    if (!enemy.alive) {
        if (!game.IsBaseAlive(enemy.team)) {
            out.reason = "No targets left";
            return finish(out);
        }
        targetX = enemyBaseX;
        targetY = enemyBaseY;
        targetIsBase = true;
    }

    // 如果贴在敌方基地旁边，直接朝基地开火
    if (targetIsBase && IsAdjacent(self.cellX, self.cellY, targetX, targetY)) {
        out.hasMove = true;
        out.moveDir = StepDirection(self.cellX, self.cellY, targetX, targetY);
        out.shoot = !self.moving;
        out.reason = "Adjacent to enemy base: fire";
        return finish(out);
    }

    // ---------- 4. Dijkstra 寻路 ----------
    int dist[ROWS][COLS];
    int prevX[ROWS][COLS];
    int prevY[ROWS][COLS];
    for (int y = 0; y < ROWS; ++y) {
        for (int x = 0; x < COLS; ++x) {
            dist[y][x] = INF;
            prevX[y][x] = -1;
            prevY[y][x] = -1;
        }
    }

    std::priority_queue<OpenNode, std::vector<OpenNode>, OpenCmp> open;
    dist[self.cellY][self.cellX] = 0;
    open.push({0, self.cellX, self.cellY});

    int reachedX = -1;
    int reachedY = -1;

    const Direction dirs[4] = {Direction::Up, Direction::Right,
                               Direction::Down, Direction::Left};

    while (!open.empty()) {
        OpenNode cur = open.top();
        open.pop();
        if (cur.cost != dist[cur.y][cur.x]) continue;

        if (targetIsBase) {
            if (IsAdjacent(cur.x, cur.y, targetX, targetY)) {
                reachedX = cur.x;
                reachedY = cur.y;
                break;
            }
        } else {
            if (cur.x == targetX && cur.y == targetY) {
                reachedX = cur.x;
                reachedY = cur.y;
                break;
            }
        }

        for (Direction d : dirs) {
            int nx = cur.x + DirDx(d);
            int ny = cur.y + DirDy(d);
            if (!map.InBounds(nx, ny)) continue;

            Tile t = map.Get(nx, ny);
            bool isGoalTile = (!targetIsBase && nx == targetX && ny == targetY);
            int stepCost = INF;

            if (isGoalTile) {
                // 敌方坦克所在格允许作为终点
                stepCost = 1;
            } else if (t == Tile::Empty) {
                stepCost = 1;
            } else if (t == Tile::Brick) {
                // 砖墙可被打破：给较高代价，只有在需要穿墙时才走
                stepCost = BRICK_COST;
            } else {
                continue; // 钢墙、基地不可通行
            }

            int nc = cur.cost + stepCost;
            if (nc < dist[ny][nx]) {
                dist[ny][nx] = nc;
                prevX[ny][nx] = cur.x;
                prevY[ny][nx] = cur.y;
                open.push({nc, nx, ny});
            }
        }
    }

    if (reachedX < 0 || reachedY < 0) {
        out.hasMove = false;
        out.shoot = !self.moving;
        out.reason = "No path: fire forward";
        return finish(out);
    }

    // 回溯到起点的第一步
    int stepX = reachedX;
    int stepY = reachedY;
    while (!(prevX[stepY][stepX] == self.cellX &&
             prevY[stepY][stepX] == self.cellY)) {
        int px = prevX[stepY][stepX];
        int py = prevY[stepY][stepX];
        if (px < 0 || py < 0) {
            out.hasMove = false;
            out.reason = "Path reconstruction failed";
            return finish(out);
        }
        stepX = px;
        stepY = py;
    }

    Direction firstDir = StepDirection(self.cellX, self.cellY, stepX, stepY);
    out.hasMove = true;
    out.moveDir = firstDir;

    if (map.IsBrick(stepX, stepY)) {
        out.shoot = !self.moving;
        out.reason = "Break brick ahead to advance";
    } else {
        out.shoot = false;
        out.reason = std::string("Path step: ") + DirName(firstDir);
    }
    return finish(out);
}

} // namespace tb