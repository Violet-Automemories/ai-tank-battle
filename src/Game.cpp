#include "Game.h"
#include "ModelAi.h"
#include "RuleAi.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace tb {

Game::Game(GameMode mode, const std::string& logDir, const ModelConfig& modelConfig,
           TankType blueType, TankType redType)
    : modelConfig_(modelConfig) {
    tankTypes_[0] = blueType;
    tankTypes_[1] = redType;
    logger_.Open(logDir);
    Reset(mode);
}

std::unique_ptr<IAiController> Game::MakeAi(bool useModel, int tankId, const char* ruleName) {
    if (!useModel) {
        return std::unique_ptr<IAiController>(new RuleAi(ruleName));
    }
    const char* suffix = (tankId == 0) ? "Blue" : "Red";
    if (!modelConfig_.IsUsable()) {
        Log(std::string("[MODEL] unavailable (") +
            (modelConfig_.error.empty() ? "config disabled" : modelConfig_.error) +
            ") -> fallback to RuleAI");
        return std::unique_ptr<IAiController>(new RuleAi(ruleName));
    }
    std::string modelName = modelConfig_.provider + "-" + suffix;
    std::string fallbackName = std::string("RuleAI-") + suffix;
    return std::unique_ptr<IAiController>(
        new ModelAi(modelName, tankId, modelConfig_, fallbackName));
}

std::string Game::GetAiName(int tankId) const {
    if (tankId < 0 || tankId > 1 || !ai_[tankId]) return "PLAYER";
    return ai_[tankId]->Name();
}

void Game::Reset(GameMode mode) {
    mode_ = mode;
    map_.Reset();
    bullets_.Clear();
    lasers_.clear();

    tanks_[0].Reset(0, Team::Blue, 5, 16, Direction::Up, tankTypes_[0]);
    tanks_[1].Reset(1, Team::Red, 19, 2, Direction::Down, tankTypes_[1]);

    ai_[0].reset();
    ai_[1].reset();

    switch (mode_) {
        case GameMode::PlayerVsRule:
            ai_[1] = MakeAi(false, 1, "RuleAI-Red");
            break;
        case GameMode::RuleVsRule:
            ai_[0] = MakeAi(false, 0, "RuleAI-Blue");
            ai_[1] = MakeAi(false, 1, "RuleAI-Red");
            break;
        case GameMode::PlayerVsModel:
            ai_[1] = MakeAi(true, 1, "RuleAI-Red");
            break;
        case GameMode::ModelVsRule:
            ai_[0] = MakeAi(true, 0, "RuleAI-Blue");
            ai_[1] = MakeAi(false, 1, "RuleAI-Red");
            break;
        case GameMode::ModelVsModel:
            ai_[0] = MakeAi(true, 0, "RuleAI-Blue");
            ai_[1] = MakeAi(true, 1, "RuleAI-Red");
            break;
    }

    for (int i = 0; i < 2; ++i) {
        lastDecision_[i] = AiDecision{};
        lastLoggedDecision_[i] = AiDecision{};
        hasLoggedDecision_[i] = false;
        decisionLogTimer_[i] = 0.0f;
        aiDecisionCount_[i] = 0;
    }

    elapsed_ = 0.0f;
    paused_ = false;
    result_ = GameResult::Running;
    resultReason_.clear();

    Log("======================================================");
    Log(std::string("[MATCH] start mode=") + ModeName(mode_) +
        " blue_ai=" + GetAiName(0) + " red_ai=" + GetAiName(1) +
        " blue_tank=" + TankTypeName(tanks_[0].type) +
        " red_tank=" + TankTypeName(tanks_[1].type) +
        " blue_hp=" + std::to_string(tanks_[0].maxHp) +
        " red_hp=" + std::to_string(tanks_[1].maxHp) +
        " blue=(" + std::to_string(tanks_[0].cellX) + "," + std::to_string(tanks_[0].cellY) + ")" +
        " red=(" + std::to_string(tanks_[1].cellX) + "," + std::to_string(tanks_[1].cellY) + ")");
}

void Game::Log(const std::string& msg) {
    std::ostringstream oss;
    oss << "[" << std::fixed << std::setprecision(2) << std::setw(6) << elapsed_ << "] " << msg;
    logger_.LogEvent(oss.str());
}

void Game::TogglePause() {
    if (result_ == GameResult::Running) {
        paused_ = !paused_;
        Log(paused_ ? "[PAUSE] game paused" : "[PAUSE] game resumed");
    }
}

void Game::Step(float dt, const PlayerInput& playerInput) {
    if (paused_ || result_ != GameResult::Running) return;
    if (dt <= 0.0f) return;
    if (dt > 0.05f) dt = 0.05f;   // 防止卡顿导致物理穿透

    elapsed_ += dt;

    for (int i = 0; i < 2; ++i) {
        bool hasMove = false;
        Direction moveDir = Direction::Up;
        bool shoot = false;
        bool useSkill = false;
        bool hasAim = false;
        float aimAngle = 0.0f;

        if (ai_[i]) {
            AiDecision d = ai_[i]->Decide(*this, i, dt);
            d.source = ai_[i]->Name();

            if (!d.SameAction(lastDecision_[i])) {
                ++aiDecisionCount_[i];
            }
            lastDecision_[i] = d;

            hasMove = d.hasMove;
            moveDir = d.moveDir;
            shoot = d.shoot;
            useSkill = d.useSkill;
            hasAim = d.hasAim;
            aimAngle = d.aimAngle;

            decisionLogTimer_[i] += dt;
            bool changed = !hasLoggedDecision_[i] ||
                           !d.SameAction(lastLoggedDecision_[i]) ||
                           d.reason != lastLoggedDecision_[i].reason;
            if (changed && decisionLogTimer_[i] >= 0.25f) {
                logger_.LogDecision(i, d.source, d.hasMove, d.moveDir, d.shoot,
                                    d.hasAim, d.aimAngle, d.reason);
                lastLoggedDecision_[i] = d;
                hasLoggedDecision_[i] = true;
                decisionLogTimer_[i] = 0.0f;
            }
        } else if (i == 0) {
            // 玩家只控制蓝方坦克
            hasMove = playerInput.hasMove;
            moveDir = playerInput.moveDir;
            shoot = playerInput.shoot;
            useSkill = playerInput.skill;
            hasAim = playerInput.hasAim;
            aimAngle = playerInput.aimAngle;
        }

        Tank& t = tanks_[i];
        const Tank& other = tanks_[1 - i];

        // 360° 独立炮塔：移动过程中也能瞄准和开火
        if (hasAim) {
            t.aimAngle = NormalizeAngle(aimAngle);
        }

        t.Update(dt, map_, other, hasMove, moveDir);

        bool castSkill = false;
        if (useSkill) {
            castSkill = TryUseSkill(i);
        }

        // Prism 的技能是“折射激光”，施放成功的这一帧用激光替代普通射击
        if (shoot && !(castSkill && t.type == TankType::Prism)) {
            TryFire(t);
        }
    }

    UpdateBullets(dt);
    UpdateLasers(dt);

    if (result_ == GameResult::Running) {
        const bool blueTankDead = !tanks_[0].alive;
        const bool redTankDead = !tanks_[1].alive;
        const bool blueBaseDead = !IsBaseAlive(Team::Blue);
        const bool redBaseDead = !IsBaseAlive(Team::Red);

        if ((blueTankDead && redTankDead) || (blueBaseDead && redBaseDead)) {
            SetResult(GameResult::Draw, "both sides destroyed");
        } else if (blueTankDead) {
            SetResult(GameResult::RedWin, "BLUE tank destroyed");
        } else if (redTankDead) {
            SetResult(GameResult::BlueWin, "RED tank destroyed");
        } else if (blueBaseDead) {
            SetResult(GameResult::RedWin, "BLUE base destroyed");
        } else if (redBaseDead) {
            SetResult(GameResult::BlueWin, "RED base destroyed");
        } else if (elapsed_ >= 180.0f) {
            SetResult(GameResult::Draw, "time limit reached");
        }
    }
}

bool Game::TryFire(Tank& t) {
    if (!t.alive) return false;
    if (t.fireCooldown > 0.0f) return false;
    if (bullets_.ActiveDirectCountForOwner(t.id) >= t.CurrentMaxActiveBullets()) return false;

    Vec2 dir = t.AimDir();
    Vec2 muzzle{t.pos.x + dir.x * 14.0f, t.pos.y + dir.y * 14.0f};

    Bullet* b = bullets_.Spawn(muzzle, dir, t.id, static_cast<int>(t.team),
                               NORMAL_BULLET_DAMAGE, BULLET_MAX_BOUNCES);
    if (!b) return false;
    b->speed = 380.0f;
    b->radius = 3.2f;

    t.fireCooldown = t.CurrentFireInterval();
    ++t.shotsFired;

    std::ostringstream oss;
    oss << "[FIRE] tank=" << t.id << " team=" << TeamName(t.team)
        << " aim=" << std::fixed << std::setprecision(1) << AngleDegrees(t.aimAngle)
        << " cell=(" << t.cellX << "," << t.cellY << ")"
        << " dmg=" << NORMAL_BULLET_DAMAGE
        << " max_bounces=" << BULLET_MAX_BOUNCES
        << (t.IsRapidFire() ? " rapid=1" : "");
    Log(oss.str());
    return true;
}

bool Game::TryUseSkill(int tankId) {
    Tank& t = tanks_[tankId];
    if (!t.alive || t.skillCooldown > 0.0f) return false;
    const TankSpec& spec = GetTankSpec(t.type);

    switch (t.type) {
        case TankType::Striker:
            t.skillActiveTimer = spec.skillDuration;
            t.skillCooldown = spec.skillCooldown;
            {
                std::ostringstream oss;
                oss << "[SKILL] tank=" << t.id << " skill=RAPID_FIRE duration="
                    << std::fixed << std::setprecision(1) << spec.skillDuration;
                Log(oss.str());
            }
            return true;

        case TankType::Bulwark:
            t.skillActiveTimer = spec.skillDuration;
            t.skillCooldown = spec.skillCooldown;
            {
                std::ostringstream oss;
                oss << "[SKILL] tank=" << t.id << " skill=MIRROR_BARRIER duration="
                    << std::fixed << std::setprecision(1) << spec.skillDuration;
                Log(oss.str());
            }
            return true;

        case TankType::Prism:
            TryFireLaser(t);
            return true;

        case TankType::Chrono: {
            Tank& other = tanks_[1 - tankId];
            const Vec2 oldPos = t.pos;
            const int oldCellX = t.cellX;
            const int oldCellY = t.cellY;
            const float targetTime = t.historyClock - 2.0f;

            int sx = 0;
            int sy = 0;
            bool found = false;

            // 找到“约 2 秒前”的历史采样起点，向后找第一个当前可站立且不同于当前位置的格子
            size_t startIdx = t.history.size();
            for (size_t i = 0; i < t.history.size(); ++i) {
                if (t.history[i].time >= targetTime) {
                    startIdx = i;
                    break;
                }
            }
            if (startIdx < t.history.size()) {
                for (size_t i = startIdx; i < t.history.size(); ++i) {
                    int cx = t.history[i].cellX;
                    int cy = t.history[i].cellY;
                    if (cx == t.cellX && cy == t.cellY) continue;
                    if (!map_.CanTankEnter(cx, cy)) continue;
                    if (other.alive && other.OccupiesCell(cx, cy)) continue;
                    sx = cx;
                    sy = cy;
                    found = true;
                    break;
                }
            }
            // 兜底：若 2 秒前的位置已不可用，则退而求其次找最近的可站立历史格
            if (!found) {
                for (size_t i = t.history.size(); i-- > 0;) {
                    int cx = t.history[i].cellX;
                    int cy = t.history[i].cellY;
                    if (cx == t.cellX && cy == t.cellY) continue;
                    if (!map_.CanTankEnter(cx, cy)) continue;
                    if (other.alive && other.OccupiesCell(cx, cy)) continue;
                    sx = cx;
                    sy = cy;
                    found = true;
                    break;
                }
            }
            if (!found) {
                Log("[SKILL] tank=" + std::to_string(t.id) +
                    " skill=TIME_REWIND skipped (no valid history)");
                return false;   // 没有可用历史位置：不消耗冷却
            }

            t.cellX = sx;
            t.cellY = sy;
            t.pos = Tank::CellCenter(sx, sy);
            t.moving = false;
            t.moveT = 0.0f;
            t.nextCellX = sx;
            t.nextCellY = sy;
            t.rewindFrom = oldPos;
            t.rewindFxTimer = 0.38f;
            t.skillCooldown = spec.skillCooldown;
            Log("[SKILL] tank=" + std::to_string(t.id) + " skill=TIME_REWIND from=(" +
                std::to_string(oldCellX) + "," + std::to_string(oldCellY) + ") to=(" +
                std::to_string(sx) + "," + std::to_string(sy) + ")");
            return true;
        }

        default:
            return false;
    }
}

void Game::TryFireLaser(Tank& t) {
    const TankSpec& spec = GetTankSpec(t.type);
    Vec2 dir = t.AimDir();
    const float stepPx = 2.0f;
    const float maxDist = 2600.0f;

    Vec2 p{t.pos.x + dir.x * 14.0f, t.pos.y + dir.y * 14.0f};
    int bounces = 0;

    LaserBeam beam;
    beam.ownerId = t.id;
    beam.team = static_cast<int>(t.team);
    beam.points[0] = p;
    beam.pointCount = 1;

    bool done = false;
    bool hitSomething = false;

    for (float travelled = 0.0f; travelled < maxDist && !done; travelled += stepPx) {
        p.x += dir.x * stepPx;
        p.y += dir.y * stepPx;

        if (p.x < 0.0f || p.x >= MAP_W || p.y < 0.0f || p.y >= MAP_H) {
            done = true;
            hitSomething = true;
            break;
        }

        int cx = static_cast<int>(p.x / TILE);
        int cy = static_cast<int>(p.y / TILE);
        if (!map_.InBounds(cx, cy)) {
            done = true;
            hitSomething = true;
            break;
        }

        Tile tile = map_.Get(cx, cy);

        if (tile == Tile::Brick) {
            map_.Set(cx, cy, Tile::Empty);
            Log("[BRICK] destroyed cell=(" + std::to_string(cx) + "," + std::to_string(cy) +
                ") owner=" + std::to_string(t.id) + " laser=1");
            done = true;
            hitSomething = true;
            break;
        }

        if (tile == Tile::Steel) {
            if (bounces >= LASER_MAX_BOUNCES) {
                done = true;
                hitSomething = true;
                break;
            }
            float ccx = (cx + 0.5f) * TILE;
            float ccy = (cy + 0.5f) * TILE;
            float dx = p.x - ccx;
            float dy = p.y - ccy;
            bool hitVertical = std::fabs(dx) > std::fabs(dy);
            if (hitVertical) {
                dir.x = -dir.x;
                if (dx < 0.0f) p.x = cx * TILE - 0.1f;
                else p.x = (cx + 1) * TILE + 0.1f;
                p.y = ccy;
            } else {
                dir.y = -dir.y;
                if (dy < 0.0f) p.y = cy * TILE - 0.1f;
                else p.y = (cy + 1) * TILE + 0.1f;
                p.x = ccx;
            }
            ++bounces;
            if (beam.pointCount < 7) {
                beam.points[beam.pointCount++] = p;
            }
            continue;
        }

        if (tile == Tile::BaseBlue || tile == Tile::BaseRed) {
            Team owner = (tile == Tile::BaseBlue) ? Team::Blue : Team::Red;
            map_.Set(cx, cy, Tile::Empty);
            Log(std::string("[BASE] destroyed team=") + TeamName(owner) + " laser=1");
            if (result_ == GameResult::Running) {
                SetResult(owner == Team::Blue ? GameResult::RedWin : GameResult::BlueWin,
                          std::string(TeamName(owner)) + " base destroyed");
            }
            done = true;
            hitSomething = true;
            break;
        }

        // 坦克命中判定（激光点落在坦克碰撞箱内）
        bool tankResolved = false;
        for (int i = 0; i < 2; ++i) {
            Tank& target = tanks_[i];
            if (!target.alive) continue;
            if (target.id == t.id && bounces == 0) continue;   // 未反弹前不会打到自己

            RectF bnd = target.Bounds();
            const float pad = 2.0f;
            if (p.x < bnd.x - pad || p.x > bnd.x + bnd.w + pad ||
                p.y < bnd.y - pad || p.y > bnd.y + bnd.h + pad) {
                continue;
            }

            if (target.HasBarrier() && target.id != t.id) {
                Log("[LASER] blocked by barrier tank=" + std::to_string(target.id));
                done = true;
                tankResolved = true;
                hitSomething = true;
                break;
            }

            ApplyTankHit(target, LASER_DAMAGE, t.id, "LASER");
            done = true;
            tankResolved = true;
            hitSomething = true;
            break;
        }
        if (tankResolved) break;
    }

    if (hitSomething) {
        if (beam.pointCount < 8) {
            beam.points[beam.pointCount++] = p;
        }
    }

    beam.life = 0.38f;
    beam.maxLife = 0.38f;
    beam.active = true;
    lasers_.push_back(beam);

    t.skillCooldown = spec.skillCooldown;
    ++t.shotsFired;

    std::ostringstream oss;
    oss << "[LASER] fire tank=" << t.id << " angle=" << std::fixed << std::setprecision(1)
        << AngleDegrees(t.aimAngle) << " bounces=" << bounces
        << " dmg=" << LASER_DAMAGE
        << " max_bounces=" << LASER_MAX_BOUNCES;
    Log(oss.str());
}

void Game::ApplyTankHit(Tank& target, int damage, int shooterId, const char* cause) {
    target.TakeDamage(damage);
    if (shooterId >= 0 && shooterId < 2 && shooterId != target.id) {
        ++tanks_[shooterId].hits;
    }
    std::ostringstream oss;
    oss << "[HIT] cause=" << cause
        << " shooter=" << shooterId << " target=" << target.id
        << " dmg=" << damage << " hp_left=" << target.hp
        << " max_hp=" << target.maxHp;
    Log(oss.str());
    if (!target.alive) {
        Log(std::string("[DEATH] tank=") + std::to_string(target.id) +
            " team=" + TeamName(target.team));
        if (result_ == GameResult::Running) {
            SetResult(target.team == Team::Blue ? GameResult::RedWin : GameResult::BlueWin,
                      std::string(TeamName(target.team)) + " tank destroyed");
        }
    }
}

void Game::UpdateBullets(float dt) {
    for (auto& b : bullets_.Items()) {
        if (!b.active) continue;

        float remaining = b.speed * dt;
        const float maxStep = 2.5f;   // 分步推进，避免高速子弹穿墙

        while (remaining > 0.0f && b.active) {
            float move = std::min(maxStep, remaining);
            remaining -= move;

            b.pos.x += b.dir.x * move;
            b.pos.y += b.dir.y * move;

            // 安全兜底：走出地图范围直接失效
            if (b.pos.x < 0.0f || b.pos.x >= MAP_W ||
                b.pos.y < 0.0f || b.pos.y >= MAP_H) {
                b.active = false;
                Log("[BORDER] bullet out of bounds owner=" + std::to_string(b.ownerId));
                break;
            }

            int cx = static_cast<int>(b.pos.x / TILE);
            int cy = static_cast<int>(b.pos.y / TILE);
            if (!map_.InBounds(cx, cy)) {
                b.active = false;
                break;
            }

            Tile tile = map_.Get(cx, cy);

            if (tile == Tile::Brick) {
                map_.Set(cx, cy, Tile::Empty);
                std::ostringstream oss;
                oss << "[BRICK] destroyed cell=(" << cx << "," << cy << ")"
                    << " owner=" << b.ownerId;
                Log(oss.str());
                b.active = false;
                break;
            }

            if (tile == Tile::Steel) {
                // 钢墙反弹（B 方案）：内部钢墙与四周边界钢墙都按法线反射
                float ccx = (cx + 0.5f) * TILE;
                float ccy = (cy + 0.5f) * TILE;
                float dx = b.pos.x - ccx;
                float dy = b.pos.y - ccy;
                bool hitVertical = std::fabs(dx) > std::fabs(dy);
                if (hitVertical) {
                    b.dir.x = -b.dir.x;
                    if (dx < 0.0f) b.pos.x = cx * TILE - b.radius - 0.05f;
                    else b.pos.x = (cx + 1) * TILE + b.radius + 0.05f;
                } else {
                    b.dir.y = -b.dir.y;
                    if (dy < 0.0f) b.pos.y = cy * TILE - b.radius - 0.05f;
                    else b.pos.y = (cy + 1) * TILE + b.radius + 0.05f;
                }
                b.dir = Normalize(b.dir);
                b.reflected = true;

                if (b.bouncesLeft > 0) {
                    --b.bouncesLeft;
                    std::ostringstream oss;
                    oss << "[STEEL] ricochet cell=(" << cx << "," << cy << ")"
                        << " angle=" << std::fixed << std::setprecision(1)
                        << AngleDegrees(std::atan2(b.dir.y, b.dir.x))
                        << " bounces_left=" << b.bouncesLeft
                        << " owner=" << b.ownerId;
                    Log(oss.str());
                    continue;
                } else {
                    b.active = false;
                    std::ostringstream oss;
                    oss << "[STEEL] absorbed cell=(" << cx << "," << cy << ")"
                        << " owner=" << b.ownerId;
                    Log(oss.str());
                    break;
                }
            }

            if (tile == Tile::BaseBlue || tile == Tile::BaseRed) {
                Team owner = (tile == Tile::BaseBlue) ? Team::Blue : Team::Red;
                map_.Set(cx, cy, Tile::Empty);
                b.active = false;
                Log(std::string("[BASE] destroyed team=") + TeamName(owner));
                if (result_ == GameResult::Running) {
                    SetResult(owner == Team::Blue ? GameResult::RedWin : GameResult::BlueWin,
                              std::string(TeamName(owner)) + " base destroyed");
                }
                break;
            }

            // 子弹与坦克碰撞（坦克碰撞箱 26x26，子弹按半径矩形处理）
            RectF bulletRect{b.pos.x - b.radius, b.pos.y - b.radius,
                             b.radius * 2.0f, b.radius * 2.0f};

            bool consumed = false;
            bool barrierReflected = false;

            for (int i = 0; i < 2; ++i) {
                Tank& t = tanks_[i];
                if (!t.alive) continue;
                // 自己的直射子弹不会打到自己；反弹后的炮弹会误伤任何人（包括发射者）
                if (t.id == b.ownerId && !b.reflected) continue;
                if (!RectsOverlap(bulletRect, t.Bounds())) continue;

                // 壁垒者的“镜面壁垒”：反弹敌方子弹（包括已经被钢墙反弹过来的敌方子弹）
                if (t.HasBarrier() && t.id != b.ownerId && b.team != static_cast<int>(t.team)) {
                    if (b.bouncesLeft <= 0) {
                        b.active = false;
                        Log("[BARRIER] absorb tank=" + std::to_string(t.id) +
                            " owner=" + std::to_string(b.ownerId));
                        consumed = true;
                        break;
                    }

                    Vec2 normal{b.pos.x - t.pos.x, b.pos.y - t.pos.y};
                    float len = Length(normal);
                    if (len < 0.001f) {
                        normal = {-b.dir.x, -b.dir.y};
                        len = 1.0f;
                    }
                    normal.x /= len;
                    normal.y /= len;

                    float dot = b.dir.x * normal.x + b.dir.y * normal.y;
                    if (dot < 0.0f) {
                        b.dir.x = b.dir.x - 2.0f * dot * normal.x;
                        b.dir.y = b.dir.y - 2.0f * dot * normal.y;
                    } else {
                        b.dir.x = normal.x;
                        b.dir.y = normal.y;
                    }
                    b.dir = Normalize(b.dir);

                    // 把子弹放到圆环外侧，避免下一帧仍与坦克重叠
                    b.pos.x = t.pos.x + normal.x * 18.5f;
                    b.pos.y = t.pos.y + normal.y * 18.5f;

                    int oldShooter = b.ownerId;
                    b.ownerId = t.id;
                    b.team = static_cast<int>(t.team);
                    b.reflected = true;
                    --b.bouncesLeft;

                    std::ostringstream oss;
                    oss << "[BARRIER] reflect tank=" << t.id
                        << " from_shooter=" << oldShooter
                        << " angle=" << std::fixed << std::setprecision(1)
                        << AngleDegrees(std::atan2(b.dir.y, b.dir.x))
                        << " bounces_left=" << b.bouncesLeft;
                    Log(oss.str());

                    barrierReflected = true;
                    break;
                }

                ApplyTankHit(t, b.damage, b.ownerId, "BULLET");
                b.active = false;
                consumed = true;
                break;
            }

            if (consumed) break;
            if (barrierReflected) continue;
        }
    }
}

void Game::UpdateLasers(float dt) {
    for (auto& beam : lasers_) {
        if (!beam.active) continue;
        beam.life -= dt;
        if (beam.life <= 0.0f) beam.active = false;
    }
    lasers_.erase(std::remove_if(lasers_.begin(), lasers_.end(),
                                 [](const LaserBeam& b) { return !b.active; }),
                  lasers_.end());
}

void Game::SetResult(GameResult r, const std::string& reason) {
    result_ = r;
    resultReason_ = reason;

    std::ostringstream oss;
    oss << "[RESULT] winner=" << ResultName(r) << " reason=\"" << reason << "\""
        << " elapsed=" << elapsed_
        << " blue_tank=" << TankTypeName(tanks_[0].type)
        << " red_tank=" << TankTypeName(tanks_[1].type)
        << " blue_hp=" << tanks_[0].hp << " red_hp=" << tanks_[1].hp
        << " blue_shots=" << tanks_[0].shotsFired << " blue_hits=" << tanks_[0].hits
        << " red_shots=" << tanks_[1].shotsFired << " red_hits=" << tanks_[1].hits
        << " bricks_destroyed=" << map_.BricksDestroyed();
    Log(oss.str());
}

bool Game::DebugSpawnBullet(int cellX, int cellY, Vec2 dir, int ownerId) {
    if (ownerId < 0 || ownerId > 1) return false;
    Vec2 p = Tank::CellCenter(cellX, cellY);
    Bullet* b = bullets_.Spawn(p, dir, ownerId, static_cast<int>(tanks_[ownerId].team),
                               NORMAL_BULLET_DAMAGE, BULLET_MAX_BOUNCES);
    return b != nullptr;
}

void Game::DebugStepBullets(float dt) {
    UpdateBullets(dt);
}

void Game::GetBaseCell(Team owner, int& outX, int& outY) const {
    if (owner == Team::Blue) {
        outX = BLUE_BASE_X;
        outY = BLUE_BASE_Y;
    } else {
        outX = RED_BASE_X;
        outY = RED_BASE_Y;
    }
}

bool Game::IsBaseAlive(Team owner) const {
    int x = 0;
    int y = 0;
    GetBaseCell(owner, x, y);
    Tile expected = (owner == Team::Blue) ? Tile::BaseBlue : Tile::BaseRed;
    return map_.Get(x, y) == expected;
}

const char* Game::ModeName(GameMode mode) {
    switch (mode) {
        case GameMode::PlayerVsRule: return "Player vs Rule AI";
        case GameMode::RuleVsRule: return "Rule AI vs Rule AI";
        case GameMode::PlayerVsModel: return "Player vs DeepSeek";
        case GameMode::ModelVsRule: return "DeepSeek vs Rule AI";
        case GameMode::ModelVsModel: return "DeepSeek vs DeepSeek";
        default: return "Unknown";
    }
}

const char* Game::ResultName(GameResult result) {
    switch (result) {
        case GameResult::Running: return "Running";
        case GameResult::BlueWin: return "BLUE_WIN";
        case GameResult::RedWin: return "RED_WIN";
        case GameResult::Draw: return "DRAW";
        default: return "Unknown";
    }
}

} // namespace tb