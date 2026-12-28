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
        " blue_tank=" + TankTypeName(tanks_[0].type) + " red_tank=" + TankTypeName(tanks_[1].type) +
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

            decisionLogTimer_[i] += dt;
            bool changed = !hasLoggedDecision_[i] ||
                           !d.SameAction(lastLoggedDecision_[i]) ||
                           d.reason != lastLoggedDecision_[i].reason;
            if (changed && decisionLogTimer_[i] >= 0.25f) {
                logger_.LogDecision(i, d.source, d.hasMove, d.moveDir, d.shoot, d.reason);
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
        }

        Tank& t = tanks_[i];
        const Tank& other = tanks_[1 - i];

        t.Update(dt, map_, other, hasMove, moveDir);

        if (useSkill) {
            TryUseSkill(i);
        }

        if (shoot) {
            TryFire(t);
        }
    }

    UpdateBullets(dt);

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

void Game::TryFire(Tank& t) {
    if (!t.alive) return;
    if (t.fireCooldown > 0.0f) return;
    if (bullets_.ActiveDirectCountForOwner(t.id) >= t.CurrentMaxActiveBullets()) return;

    bool piercing = false;
    int damage = 25;
    if (t.type == TankType::Artillery && t.piercingArmed) {
        piercing = true;
        damage = 50;
        t.piercingArmed = false;
    }

    float vx = DirVecX(t.dir);
    float vy = DirVecY(t.dir);
    Vec2 muzzle{t.pos.x + vx * 12.0f, t.pos.y + vy * 12.0f};

    Bullet* b = bullets_.Spawn(muzzle, t.dir, t.id, static_cast<int>(t.team),
                               damage, piercing, piercing ? 0 : 2);
    if (b) {
        b->speed = piercing ? 420.0f : 360.0f;
        b->radius = piercing ? 4.5f : 3.0f;
    } else {
        return;
    }

    t.fireCooldown = t.CurrentFireInterval();
    ++t.shotsFired;

    std::ostringstream oss;
    oss << "[FIRE] tank=" << t.id << " team=" << TeamName(t.team)
        << " dir=" << DirName(t.dir)
        << " cell=(" << t.cellX << "," << t.cellY << ")"
        << " dmg=" << damage << (piercing ? " piercing=1" : "");
    Log(oss.str());
}

void Game::TryUseSkill(int tankId) {
    Tank& t = tanks_[tankId];
    if (!t.alive || t.skillCooldown > 0.0f) return;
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
            break;

        case TankType::Guardian:
            t.skillActiveTimer = spec.skillDuration;
            t.skillCooldown = spec.skillCooldown;
            {
                std::ostringstream oss;
                oss << "[SKILL] tank=" << t.id << " skill=ENERGY_SHIELD duration="
                    << std::fixed << std::setprecision(1) << spec.skillDuration;
                Log(oss.str());
            }
            break;

        case TankType::Scout: {
            Tank& other = tanks_[1 - tankId];
            if (t.moving) {
                t.cellX = t.nextCellX;
                t.cellY = t.nextCellY;
                t.pos = Tank::CellCenter(t.cellX, t.cellY);
                t.moving = false;
                t.moveT = 0.0f;
            }
            Vec2 from = t.pos;
            int moved = 0;
            for (int step = 0; step < 3; ++step) {
                int nx = t.cellX + DirDx(t.dir);
                int ny = t.cellY + DirDy(t.dir);
                if (!map_.CanTankEnter(nx, ny)) break;
                if (other.alive && other.OccupiesCell(nx, ny)) break;
                t.cellX = nx;
                t.cellY = ny;
                ++moved;
            }
            if (moved == 0) return;   // 前方被挡：不消耗冷却
            t.pos = Tank::CellCenter(t.cellX, t.cellY);
            t.dashFrom = from;
            t.dashFxTimer = 0.28f;
            t.skillCooldown = spec.skillCooldown;
            Log("[SKILL] tank=" + std::to_string(t.id) + " skill=DASH moved=" +
                std::to_string(moved) + " cell=(" + std::to_string(t.cellX) + "," +
                std::to_string(t.cellY) + ")");
            break;
        }

        case TankType::Artillery:
            t.piercingArmed = true;
            t.skillCooldown = spec.skillCooldown;
            Log("[SKILL] tank=" + std::to_string(t.id) + " skill=PIERCING_SHELL armed=1");
            break;

        default:
            break;
    }
}

void Game::UpdateBullets(float dt) {
    for (auto& b : bullets_.Items()) {
        if (!b.active) continue;

        float remaining = b.speed * dt;
        const float maxStep = 3.0f;   // 分步推进，避免高速子弹穿墙

        while (remaining > 0.0f && b.active) {
            float move = std::min(maxStep, remaining);
            remaining -= move;

            b.pos.x += DirVecX(b.dir) * move;
            b.pos.y += DirVecY(b.dir) * move;

            if (b.pos.x < 0.0f || b.pos.x >= MAP_W ||
                b.pos.y < 0.0f || b.pos.y >= MAP_H) {
                b.active = false;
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
                if (!b.piercing) {
                    b.active = false;
                    break;
                }
            }

            if (tile == Tile::Steel) {
                bool boundary = (cx == 0 || cx == COLS - 1 || cy == 0 || cy == ROWS - 1);
                if (b.piercing) {
                    if (!boundary) {
                        map_.Set(cx, cy, Tile::Empty);
                        std::ostringstream oss;
                        oss << "[STEEL] pierced cell=(" << cx << "," << cy << ")"
                            << " owner=" << b.ownerId;
                        Log(oss.str());
                        // 穿甲弹继续飞行
                    } else {
                        b.active = false;
                        break;
                    }
                } else if (!boundary && b.bouncesLeft > 0) {
                    // 内部钢墙反弹：方向按法线反射，退回撞击前的位置，避免卡在墙格里
                    Direction oldDir = b.dir;
                    switch (oldDir) {
                        case Direction::Up: b.dir = Direction::Down; break;
                        case Direction::Down: b.dir = Direction::Up; break;
                        case Direction::Left: b.dir = Direction::Right; break;
                        case Direction::Right: b.dir = Direction::Left; break;
                    }
                    b.pos.x -= DirVecX(oldDir) * (move + 0.5f);
                    b.pos.y -= DirVecY(oldDir) * (move + 0.5f);
                    --b.bouncesLeft;
                    b.reflected = true;
                    std::ostringstream oss;
                    oss << "[STEEL] ricochet cell=(" << cx << "," << cy << ")"
                        << " dir=" << DirName(oldDir) << "->" << DirName(b.dir)
                        << " bounces_left=" << b.bouncesLeft << " owner=" << b.ownerId;
                    Log(oss.str());
                    continue;
                } else {
                    b.active = false;
                    std::ostringstream oss;
                    if (boundary) {
                        // 地图边界：子弹直接飞出/被边界吸收，不再反弹回来
                        oss << "[EDGE] bullet left map cell=(" << cx << "," << cy << ")"
                            << " owner=" << b.ownerId;
                    } else {
                        oss << "[STEEL] bullet stopped cell=(" << cx << "," << cy << ")"
                            << " owner=" << b.ownerId;
                    }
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

            // 子弹与坦克碰撞（坦克碰撞箱 26x26，子弹按 6x6 矩形处理）
            RectF bulletRect{b.pos.x - b.radius, b.pos.y - b.radius,
                             b.radius * 2.0f, b.radius * 2.0f};

            for (int i = 0; i < 2; ++i) {
                Tank& t = tanks_[i];
                if (!t.alive) continue;
                if (t.id == b.ownerId && !b.reflected) continue;
                if (!RectsOverlap(bulletRect, t.Bounds())) continue;

                bool shielded = t.IsShielded();
                int dmg = shielded ? 0 : b.damage;
                if (!shielded) t.TakeDamage(dmg);
                if (b.ownerId >= 0 && b.ownerId < 2) {
                    ++tanks_[b.ownerId].hits;
                }
                b.active = false;

                std::ostringstream oss;
                oss << "[HIT] shooter=" << b.ownerId << " target=" << t.id
                    << " dmg=" << dmg << " hp_left=" << t.hp;
                if (shielded) oss << " SHIELD_BLOCKED";
                Log(oss.str());

                if (!t.alive) {
                    Log(std::string("[DEATH] tank=") + std::to_string(t.id) +
                        " team=" + TeamName(t.team));
                    if (result_ == GameResult::Running) {
                        SetResult(t.team == Team::Blue ? GameResult::RedWin : GameResult::BlueWin,
                                  std::string(TeamName(t.team)) + " tank destroyed");
                    }
                }
                break;
            }
        }
    }
}

void Game::SetResult(GameResult r, const std::string& reason) {
    result_ = r;
    resultReason_ = reason;

    std::ostringstream oss;
    oss << "[RESULT] winner=" << ResultName(r) << " reason=\"" << reason << "\""
        << " elapsed=" << elapsed_
        << " blue_hp=" << tanks_[0].hp << " red_hp=" << tanks_[1].hp
        << " blue_shots=" << tanks_[0].shotsFired << " blue_hits=" << tanks_[0].hits
        << " red_shots=" << tanks_[1].shotsFired << " red_hits=" << tanks_[1].hits
        << " bricks_destroyed=" << map_.BricksDestroyed();
    Log(oss.str());
}

bool Game::DebugSpawnBullet(int cellX, int cellY, Direction dir, int ownerId) {
    if (ownerId < 0 || ownerId > 1) return false;
    Vec2 p = Tank::CellCenter(cellX, cellY);
    Bullet* b = bullets_.Spawn(p, dir, ownerId, static_cast<int>(tanks_[ownerId].team),
                               25, false, 2);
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