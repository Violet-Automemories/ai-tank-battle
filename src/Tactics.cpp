#include "Tactics.h"
#include "Game.h"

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

RayHit TraceRay(const Game& game, int shooterId, Direction d) {
    const Tank& self = game.GetTank(shooterId);
    const Tank& enemy = game.GetTank(1 - shooterId);
    const Map& map = game.GetMap();

    RayHit hit;
    int x = self.cellX + DirDx(d);
    int y = self.cellY + DirDy(d);
    int step = 1;
    while (map.InBounds(x, y)) {
        if (enemy.alive && enemy.OccupiesCell(x, y)) {
            hit.kind = RayKind::EnemyTank;
            hit.distance = step;
            return hit;
        }
        Tile t = map.Get(x, y);
        if (t == Tile::Brick) {
            hit.kind = RayKind::Brick;
            hit.distance = step;
            return hit;
        }
        if (t == Tile::Steel) {
            hit.kind = RayKind::Steel;
            hit.distance = step;
            return hit;
        }
        if (t == Tile::BaseBlue || t == Tile::BaseRed) {
            Team owner = (t == Tile::BaseBlue) ? Team::Blue : Team::Red;
            hit.kind = (owner == self.team) ? RayKind::OwnBase : RayKind::EnemyBase;
            hit.distance = step;
            return hit;
        }
        x += DirDx(d);
        y += DirDy(d);
        ++step;
    }

    // 地图外围是钢墙，正常不会走到这里；保留 Clear 作为边界保护
    hit.kind = RayKind::Clear;
    hit.distance = step;
    return hit;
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