#include "Tank.h"

#include <algorithm>

namespace tb {

namespace {
constexpr float kHistoryWindow = 2.25f;   // 保留略多于 2 秒的历史，供时间回溯选取
constexpr float kHistoryStep = 0.05f;     // 20Hz 采样
} // namespace

void Tank::Reset(int newId, Team newTeam, int cx, int cy, Direction d, TankType newType) {
    id = newId;
    team = newTeam;
    type = newType;
    const TankSpec& spec = GetTankSpec(type);

    cellX = cx;
    cellY = cy;
    dir = d;
    aimAngle = DirAngle(d);
    pos = CellCenter(cx, cy);

    moving = false;
    nextCellX = cx;
    nextCellY = cy;
    moveT = 0.0f;
    speed = spec.speed;

    hp = spec.maxHp;
    maxHp = spec.maxHp;
    alive = true;

    fireCooldown = 0.0f;
    fireInterval = spec.fireInterval;
    maxActiveBullets = spec.maxActiveBullets;

    skillCooldown = 0.0f;
    skillCooldownMax = spec.skillCooldown;
    skillActiveTimer = 0.0f;

    history.clear();
    historyClock = 0.0f;
    historySampleTimer = 0.0f;
    history.push_back({0.0f, cx, cy});

    hitFlash = 0.0f;
    rewindFxTimer = 0.0f;
    rewindFrom = pos;

    shotsFired = 0;
    hits = 0;
}

Vec2 Tank::CellCenter(int cx, int cy) {
    return {cx * TILE + TILE * 0.5f, cy * TILE + TILE * 0.5f};
}

void Tank::SnapToCell() {
    pos = CellCenter(cellX, cellY);
}

bool Tank::OccupiesCell(int cx, int cy) const {
    if (!alive) return false;
    if (cellX == cx && cellY == cy) return true;
    if (moving && nextCellX == cx && nextCellY == cy) return true;
    return false;
}

RectF Tank::Bounds() const {
    const float half = 13.0f;
    return {pos.x - half, pos.y - half, half * 2.0f, half * 2.0f};
}

float Tank::CurrentFireInterval() const {
    if (IsRapidFire()) {
        return GetTankSpec(type).fireInterval * 0.32f;
    }
    return fireInterval;
}

int Tank::CurrentMaxActiveBullets() const {
    if (IsRapidFire()) {
        return std::max(4, maxActiveBullets);
    }
    return maxActiveBullets;
}

void Tank::Update(float dt, const Map& map, const Tank& other,
                  bool hasMove, Direction moveDir) {
    if (fireCooldown > 0.0f) fireCooldown = std::max(0.0f, fireCooldown - dt);
    if (skillCooldown > 0.0f) skillCooldown = std::max(0.0f, skillCooldown - dt);
    if (skillActiveTimer > 0.0f) skillActiveTimer = std::max(0.0f, skillActiveTimer - dt);
    if (hitFlash > 0.0f) hitFlash = std::max(0.0f, hitFlash - dt);
    if (rewindFxTimer > 0.0f) rewindFxTimer = std::max(0.0f, rewindFxTimer - dt);

    if (!alive) return;

    // 记录最近 2 秒的位置历史（给 Chrono 的时间回溯用）
    historyClock += dt;
    historySampleTimer += dt;
    if (historySampleTimer >= kHistoryStep) {
        historySampleTimer = 0.0f;
        history.push_back({historyClock, cellX, cellY});
        while (history.size() > 1 && history.front().time < historyClock - kHistoryWindow) {
            history.erase(history.begin());
        }
    }

    if (moving) {
        moveT += speed * dt / static_cast<float>(TILE);
        if (moveT >= 1.0f) {
            cellX = nextCellX;
            cellY = nextCellY;
            pos = CellCenter(cellX, cellY);
            moving = false;
            moveT = 0.0f;
        } else {
            Vec2 from = CellCenter(cellX, cellY);
            Vec2 to = CellCenter(nextCellX, nextCellY);
            pos = Lerp(from, to, moveT);
        }
        return;
    }

    if (!hasMove) return;

    // 先转向，再前进：避免连续变向导致穿墙
    if (moveDir != dir) {
        dir = moveDir;
        return;
    }

    int nx = cellX + DirDx(dir);
    int ny = cellY + DirDy(dir);

    if (map.CanTankEnter(nx, ny) && !other.OccupiesCell(nx, ny)) {
        moving = true;
        nextCellX = nx;
        nextCellY = ny;
        moveT = 0.0f;
    }
}

void Tank::TakeDamage(int damage) {
    if (!alive) return;
    if (damage <= 0) return;
    hp = std::max(0, hp - damage);
    hitFlash = 0.18f;
    if (hp == 0) {
        alive = false;
        moving = false;
    }
}

} // namespace tb