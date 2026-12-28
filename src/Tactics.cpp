#include "Tactics.h"
#include "Game.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <vector>

namespace tb {

namespace {

constexpr int kInf = 1000000000;
constexpr int kBrickCost = 6;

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

Direction StepDirection(int fx, int fy, int tx, int ty) {
    if (tx > fx) return Direction::Right;
    if (tx < fx) return Direction::Left;
    if (ty > fy) return Direction::Down;
    return Direction::Up;
}

} // namespace

float BearingRadians(Vec2 from, Vec2 to) {
    return std::atan2(to.y - from.y, to.x - from.x);
}

float BearingDegrees(Vec2 from, Vec2 to) {
    return AngleDegrees(BearingRadians(from, to));
}

LineOfSight CheckLineOfSight(const Game& game, int shooterId, Vec2 target,
                             bool targetIsBase, int targetCellX, int targetCellY) {
    LineOfSight los;
    const Tank& self = game.GetTank(shooterId);
    const Map& map = game.GetMap();

    Vec2 from = self.pos;
    Vec2 delta = target - from;
    float dist = Length(delta);
    if (dist < 0.5f) {
        los.clear = true;
        return los;
    }

    const float step = 3.0f;
    int steps = std::max(1, static_cast<int>(dist / step));
    for (int i = 1; i <= steps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(steps);
        Vec2 p{from.x + delta.x * t, from.y + delta.y * t};
        if (p.x < 0.0f || p.x >= MAP_W || p.y < 0.0f || p.y >= MAP_H) {
            los.clear = false;
            los.blocker = "out_of_bounds";
            los.distancePx = dist * t;
            return los;
        }
        int cx = static_cast<int>(p.x / TILE);
        int cy = static_cast<int>(p.y / TILE);
        Tile tile = map.Get(cx, cy);
        if (tile == Tile::Empty) continue;
        if ((tile == Tile::BaseBlue || tile == Tile::BaseRed) &&
            targetIsBase && cx == targetCellX && cy == targetCellY) {
            continue;   // 这就是我们要打的敌方基地
        }
        los.clear = false;
        los.distancePx = dist * t;
        if (tile == Tile::Brick) los.blocker = "brick";
        else if (tile == Tile::Steel) los.blocker = "steel";
        else los.blocker = "base";
        return los;
    }

    los.clear = true;
    los.blocker = "none";
    los.distancePx = dist;
    return los;
}

bool FindBestShotAngle(const Game& game, int selfId, float& outAngleRad, RayKind& outKind) {
    const Tank& self = game.GetTank(selfId);
    const Tank& enemy = game.GetTank(1 - selfId);

    // 1) 先看敌方基地：打掉直接获胜
    if (game.IsBaseAlive(enemy.team)) {
        int bx = 0, by = 0;
        game.GetBaseCell(enemy.team, bx, by);
        Vec2 basePos = Tank::CellCenter(bx, by);
        LineOfSight los = CheckLineOfSight(game, selfId, basePos, true, bx, by);
        if (los.clear) {
            outAngleRad = BearingRadians(self.pos, basePos);
            outKind = RayKind::EnemyBase;
            return true;
        }
    }

    // 2) 再看敌方坦克
    if (enemy.alive) {
        LineOfSight los = CheckLineOfSight(game, selfId, enemy.pos, false);
        if (los.clear) {
            outAngleRad = BearingRadians(self.pos, enemy.pos);
            outKind = RayKind::EnemyTank;
            return true;
        }
    }
    return false;
}

PathAdvice ComputePathAdvice(const Game& game, int selfId, int targetX, int targetY,
                             bool stopAdjacent) {
    const Tank& self = game.GetTank(selfId);
    const Map& map = game.GetMap();

    PathAdvice advice;
    if (!map.InBounds(self.cellX, self.cellY)) return advice;

    int dist[ROWS][COLS];
    int prevX[ROWS][COLS];
    int prevY[ROWS][COLS];
    for (int y = 0; y < ROWS; ++y) {
        for (int x = 0; x < COLS; ++x) {
            dist[y][x] = kInf;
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

        if (stopAdjacent) {
            if (std::abs(cur.x - targetX) + std::abs(cur.y - targetY) == 1) {
                reachedX = cur.x;
                reachedY = cur.y;
                break;
            }
        } else if (cur.x == targetX && cur.y == targetY) {
            reachedX = cur.x;
            reachedY = cur.y;
            break;
        }

        for (Direction d : dirs) {
            int nx = cur.x + DirDx(d);
            int ny = cur.y + DirDy(d);
            if (!map.InBounds(nx, ny)) continue;

            Tile t = map.Get(nx, ny);
            bool isGoalTile = (!stopAdjacent && nx == targetX && ny == targetY);
            int stepCost = kInf;
            if (isGoalTile) {
                stepCost = 1;
            } else if (t == Tile::Empty) {
                stepCost = 1;
            } else if (t == Tile::Brick) {
                stepCost = kBrickCost;
            } else {
                continue;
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

    if (reachedX < 0 || reachedY < 0) return advice;

    advice.reachable = true;
    advice.steps = dist[reachedY][reachedX];

    // 起点本身就是“目标相邻格”：无需移动
    if (reachedX == self.cellX && reachedY == self.cellY) {
        advice.firstDir = StepDirection(self.cellX, self.cellY, targetX, targetY);
        advice.nextIsBrick = false;
        return advice;
    }

    int stepX = reachedX;
    int stepY = reachedY;
    while (!(prevX[stepY][stepX] == self.cellX && prevY[stepY][stepX] == self.cellY)) {
        int px = prevX[stepY][stepX];
        int py = prevY[stepY][stepX];
        if (px < 0 || py < 0) {
            advice.reachable = false;
            return advice;
        }
        stepX = px;
        stepY = py;
    }

    advice.firstDir = StepDirection(self.cellX, self.cellY, stepX, stepY);
    advice.nextIsBrick = map.IsBrick(stepX, stepY);
    return advice;
}

} // namespace tb