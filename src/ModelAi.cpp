#include "ModelAi.h"
#include "Game.h"
#include "HttpClient.h"
#include "JsonUtil.h"
#include "RuleAi.h"
#include "Tactics.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace tb {

namespace {

const char* kSystemPrompt = R"TXT(You are the commander AI of one tank in a real-time 2D grid battle. Reply with ONLY one valid JSON object, no markdown:
{"move":"up|down|left|right|none","aim":0-359,"shoot":true|false,"skill":true|false,"reason":"short English, max 12 words"}

AIMING (360-degree turret, independent from the hull)
- "aim" is the turret angle in degrees, 0=right/east, 90=down/south, 180=left/west, 270=up/north. Any angle 0-359 is allowed (e.g. 45 points down-right).
- The turret can aim and fire while the hull is moving. "move" controls the hull (grid movement), "aim" controls the turret; they are independent in the SAME reply.
- Bullets fly at any angle and can hit anything not protected by cover; they do NOT pass through brick walls, steel walls, tanks or bases.

EXECUTOR
- Your command is repeated while you think, so the tank does not stop between replies.
- A reflex layer automatically aims and fires when there is a clear line to the enemy base or enemy tank; it keeps your "move" instruction, so you can move and shoot at the same time.
- If you move toward a brick cell, the reflex layer aims at that brick and digs it.

ACTIVE SKILL (each tank has ONE fixed skill; set "skill":true to use it when READY)
- STRIKER (4 HP, fast): RAPID FIRE = 2.5s ultra-fast fire, cooldown 12s. Use in a fight or when close.
- BULWARK (6 HP, slow heavy armor): MIRROR BARRIER = 3s circular barrier that reflects enemy bullets back (bounced bullets can hurt anyone), cooldown 15s. Use when under fire, close to enemy, or low HP.
- PRISM (4 HP, laser): REFRACT LASER = fires a 2-damage laser this frame instead of a normal shot; the laser reflects off steel walls up to 5 times and is blocked by the enemy barrier, cooldown 10s. Use only when you have a clear line to an enemy tank or the enemy base.
- CHRONO (3 HP, fastest): TIME REWIND = teleport back to your position 2 seconds ago, cooldown 12s. Use when low HP (ideally after you have moved, so the old position is different) to escape.
- Never set "skill":true while it is cooling down (wasted). The prompt says READY or cooling.

GAME RULES
- Map: 25 columns (x=0..24, left to right) x 19 rows (y=0..18, top to bottom).
- Map symbols: '.' empty, '#' brick wall (one hit destroys it), 'S' steel wall. Every steel wall, INCLUDING the outer border, RICOCHETS bullets; each bullet bounces at most 5 times, then the next steel hit absorbs it.
- After a bullet bounces off steel or a barrier it can hurt ANY tank, including its shooter. Never shoot at a steel wall if the ricochet could come back to you or your own base.
- Each tank has separate grid HP called pips: normal bullet = 1 pip, laser = 2 pips. STRIKER 4, BULWARK 6, PRISM 4, CHRONO 3.
- "move": grid movement one cell; if the hull faces another way it turns first, then drives. "none" holds position.
- "shoot": fires when reload is ready, limited by the number of un-bounced direct bullets alive (max 2; more during RAPID FIRE).
- Victory: destroy the enemy tank or enemy base. Defeat: your tank or base is destroyed. Time limit 180s.

HOW TO WIN
1. If the advisor says you can hit the enemy base, set that exact aim and shoot=true NOW (instant win).
2. If you can hit the enemy tank, set that exact aim and shoot=true NOW, and keep moving to dodge.
3. Otherwise follow the advisor route; keep aim pointed at the route or the next brick.
4. Use your fixed skill at the right moment. STRIKER/BULWARK want a fight; PRISM wants a clear line; CHRONO wants to escape when low.
5. Never sit still for long. Never aim at your own base.)TXT";

std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string TrimSpaces(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// Raylib 默认字体只支持 ASCII，这里把模型返回的原因清洗为可显示的英文/符号
std::string SanitizeAscii(const std::string& s, size_t maxLen) {
    std::string out;
    out.reserve(std::min(s.size(), maxLen));
    bool lastSpace = true;
    for (unsigned char c : s) {
        char ch = ' ';
        if (c >= 32 && c < 127) ch = static_cast<char>(c);
        if (std::isspace(static_cast<unsigned char>(ch))) {
            if (!lastSpace) out.push_back(' ');
            lastSpace = true;
        } else {
            out.push_back(ch);
            lastSpace = false;
        }
        if (out.size() >= maxLen) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

char TileSymbol(Tile t) {
    switch (t) {
        case Tile::Brick: return '#';
        case Tile::Steel: return 'S';
        case Tile::BaseBlue: return 'B';
        case Tile::BaseRed: return 'R';
        default: return '.';
    }
}

const char* TileWord(Tile t) {
    switch (t) {
        case Tile::Brick: return "brick";
        case Tile::Steel: return "steel";
        case Tile::BaseBlue: return "blue_base";
        case Tile::BaseRed: return "red_base";
        default: return "empty";
    }
}

std::string AdjacentSummary(const Game& game, int selfId, Direction d) {
    const Tank& self = game.GetTank(selfId);
    const Tank& enemy = game.GetTank(1 - selfId);
    const Map& map = game.GetMap();

    int x = self.cellX + DirDx(d);
    int y = self.cellY + DirDy(d);
    if (!map.InBounds(x, y)) return "out_of_bounds";
    if (enemy.alive && enemy.OccupiesCell(x, y)) return "enemy_tank";
    return TileWord(map.Get(x, y));
}

std::string ActiveBulletSummary(const Game& game) {
    std::ostringstream oss;
    int count = 0;
    for (const auto& b : game.GetBullets().Items()) {
        if (!b.active) continue;
        if (count > 0) oss << "; ";
        int bx = static_cast<int>(b.pos.x / TILE);
        int by = static_cast<int>(b.pos.y / TILE);
        oss << (b.team == 0 ? "BLUE" : "RED")
            << " bullet owner=" << b.ownerId
            << " angle=" << std::fixed << std::setprecision(1)
            << AngleDegrees(std::atan2(b.dir.y, b.dir.x))
            << " cell=(" << bx << "," << by << ")"
            << " bounces_left=" << b.bouncesLeft
            << (b.reflected ? " reflected" : "");
        ++count;
        if (count >= 8) {
            oss << "; ...";
            break;
        }
    }
    if (count == 0) return "none";
    return oss.str();
}

std::string MapRows(const Game& game) {
    const Map& map = game.GetMap();
    std::ostringstream oss;
    oss << "   0123456789012345678901234\n";
    for (int y = 0; y < ROWS; ++y) {
        oss << (y < 10 ? "0" : "") << y << " ";
        for (int x = 0; x < COLS; ++x) {
            oss << TileSymbol(map.Get(x, y));
        }
        oss << "\n";
    }
    return oss.str();
}

std::string DescribeRoute(const char* name, const PathAdvice& p) {
    std::ostringstream oss;
    oss << "route_to_" << name << ": ";
    if (!p.reachable) {
        oss << "NO ROUTE";
    } else {
        oss << p.steps << " steps, first move " << DirName(p.firstDir)
            << ", next cell " << (p.nextIsBrick ? "BRICK (shoot to dig)" : "open");
    }
    return oss.str();
}

std::string DescribeLos(const char* name, const LineOfSight& los) {
    std::ostringstream oss;
    oss << name << ": LOS=";
    if (los.clear) {
        oss << "clear";
    } else {
        oss << "blocked_by_" << los.blocker << " at " << static_cast<int>(los.distancePx) << "px";
    }
    return oss.str();
}

bool ExtractAim(const std::string& content, float& outRad) {
    double value = 0.0;
    bool ok = ExtractNumberField(content, "aim", value);
    if (!ok) ok = ExtractNumberField(content, "aim_angle", value);
    if (!ok) {
        std::string s;
        if (ExtractStringField(content, "aim", s) || ExtractStringField(content, "aim_angle", s)) {
            const char* begin = s.c_str();
            char* end = nullptr;
            double v = std::strtod(begin, &end);
            if (end != begin) {
                value = v;
                ok = true;
            }
        }
    }
    if (!ok) return false;
    outRad = NormalizeAngle(static_cast<float>(value) * kDegToRad);
    return true;
}

bool ParseDecisionContent(const std::string& content, AiDecision& out, std::string& error) {
    std::string moveStr;
    if (!ExtractStringField(content, "move", moveStr)) {
        error = "model reply missing 'move'";
        return false;
    }

    std::string move = ToLower(TrimSpaces(moveStr));
    out = AiDecision{};
    if (move.empty() || move == "none" || move == "stay" || move == "wait" || move == "hold") {
        out.hasMove = false;
    } else if (move == "up" || move == "north" || move == "w") {
        out.hasMove = true;
        out.moveDir = Direction::Up;
    } else if (move == "down" || move == "south" || move == "s") {
        out.hasMove = true;
        out.moveDir = Direction::Down;
    } else if (move == "left" || move == "west" || move == "a") {
        out.hasMove = true;
        out.moveDir = Direction::Left;
    } else if (move == "right" || move == "east" || move == "d") {
        out.hasMove = true;
        out.moveDir = Direction::Right;
    } else {
        error = "invalid move: " + SanitizeAscii(moveStr, 24);
        return false;
    }

    float aimRad = 0.0f;
    if (ExtractAim(content, aimRad)) {
        out.hasAim = true;
        out.aimAngle = aimRad;
    }

    bool shoot = false;
    if (ExtractBoolField(content, "shoot", shoot)) {
        out.shoot = shoot;
    }

    bool useSkill = false;
    if (ExtractBoolField(content, "skill", useSkill) ||
        ExtractBoolField(content, "use_skill", useSkill)) {
        out.useSkill = useSkill;
    }

    std::string reason;
    if (ExtractStringField(content, "reason", reason)) {
        reason = SanitizeAscii(reason, 72);
    }
    if (reason.empty()) reason = "model decision";
    out.reason = reason;
    return true;
}

} // namespace

struct ModelAi::RequestState {
    std::mutex mtx;
    bool done = false;
    bool ok = false;
    int httpStatus = 0;
    std::string content;
    std::string error;
};

ModelAi::ModelAi(std::string name, int /*selfId*/, ModelConfig config, std::string fallbackName)
    : name_(std::move(name)),
      config_(std::move(config)),
      fallback_(new RuleAi(std::move(fallbackName))) {}

ModelAi::~ModelAi() = default;

void ModelAi::Reset() {
    inflight_.reset();
    active_ = AiDecision{};
    hasActive_ = false;
    actionTimer_ = 0.0f;
    launchDelay_ = 0.0f;
    retryCooldown_ = 0.0f;
    lastError_.clear();
    everSucceeded_ = false;
    successCount_ = 0;
    failureCount_ = 0;
    fallback_->Reset();
}

std::string ModelAi::BuildUserPrompt(const Game& game, int selfId) const {
    const Tank& self = game.GetTank(selfId);
    const Tank& enemy = game.GetTank(1 - selfId);

    int blueBaseX = 0, blueBaseY = 0, redBaseX = 0, redBaseY = 0;
    game.GetBaseCell(Team::Blue, blueBaseX, blueBaseY);
    game.GetBaseCell(Team::Red, redBaseX, redBaseY);

    const bool selfIsBlue = (self.team == Team::Blue);
    const int enemyBaseX = selfIsBlue ? redBaseX : blueBaseX;
    const int enemyBaseY = selfIsBlue ? redBaseY : blueBaseY;

    const int ownBullets = game.GetBullets().ActiveDirectCountForOwner(selfId);
    const bool reloadReady = self.fireCooldown <= 0.001f && ownBullets < self.CurrentMaxActiveBullets();

    std::ostringstream oss;
    oss << "Time: " << static_cast<int>(game.GetElapsed() * 10) / 10.0f << "s\n";
    oss << "YOU are " << TeamName(self.team) << " (id=" << selfId
        << "). Enemy is " << TeamName(enemy.team) << " (id=" << (1 - selfId) << ").\n";

    const TankSpec& selfSpec = GetTankSpec(self.type);
    const TankSpec& enemySpec = GetTankSpec(enemy.type);
    oss << "YOUR TANK: " << selfSpec.name << " cell=(" << self.cellX << "," << self.cellY << ")"
        << " hull_facing=" << DirName(self.dir)
        << " aim_deg=" << std::fixed << std::setprecision(1) << AngleDegrees(self.aimAngle)
        << " moving=" << (self.moving ? "yes" : "no")
        << " hp_pips=" << self.hp << "/" << self.maxHp
        << " alive=" << (self.alive ? "yes" : "no")
        << " reload_ready=" << (reloadReady ? "yes" : "no")
        << " active_direct_bullets=" << ownBullets << "/" << self.CurrentMaxActiveBullets()
        << "\n";
    oss << "YOUR SKILL: " << selfSpec.skillName << " (" << selfSpec.skillDesc << ")"
        << " status=" << (self.skillCooldown <= 0.0f
                              ? std::string("READY")
                              : ("cooling " + std::to_string(static_cast<int>(self.skillCooldown * 10) / 10.0) + "s"))
        << (self.skillActiveTimer > 0.0f
                ? (" ACTIVE " + std::to_string(static_cast<int>(self.skillActiveTimer * 10) / 10.0) + "s left")
                : "")
        << "\n";

    oss << "ENEMY TANK: " << enemySpec.name << " cell=(" << enemy.cellX << "," << enemy.cellY << ")"
        << " hp_pips=" << enemy.hp << "/" << enemy.maxHp
        << " alive=" << (enemy.alive ? "yes" : "no")
        << " skill=" << enemySpec.skillName
        << " status=" << (enemy.skillCooldown <= 0.0f ? "READY" : "cooling")
        << (enemy.skillActiveTimer > 0.0f ? " ACTIVE" : "")
        << ((enemy.type == TankType::Bulwark && enemy.HasBarrier()) ? " BARRIER_UP" : "")
        << "\n";

    oss << "YOUR BASE: " << TeamName(self.team) << " base at ("
        << (selfIsBlue ? blueBaseX : redBaseX) << ","
        << (selfIsBlue ? blueBaseY : redBaseY) << ")"
        << " alive=" << (game.IsBaseAlive(self.team) ? "yes" : "no") << "\n";
    oss << "ENEMY BASE: " << TeamName(enemy.team) << " base at (" << enemyBaseX << "," << enemyBaseY << ")"
        << " alive=" << (game.IsBaseAlive(enemy.team) ? "yes" : "no") << "\n";

    oss << "ADJACENT CELLS (from your tank): "
        << "up=" << AdjacentSummary(game, selfId, Direction::Up) << ", "
        << "right=" << AdjacentSummary(game, selfId, Direction::Right) << ", "
        << "down=" << AdjacentSummary(game, selfId, Direction::Down) << ", "
        << "left=" << AdjacentSummary(game, selfId, Direction::Left) << "\n";

    // ---------- 360° 瞄准信息 ----------
    const bool baseAlive = game.IsBaseAlive(enemy.team);
    const Vec2 basePos = Tank::CellCenter(enemyBaseX, enemyBaseY);
    const float baseBearing = BearingDegrees(self.pos, basePos);
    const float baseDist = Length(basePos - self.pos);
    const LineOfSight baseLos = CheckLineOfSight(game, selfId, basePos, true, enemyBaseX, enemyBaseY);

    const float tankBearing = enemy.alive ? BearingDegrees(self.pos, enemy.pos) : 0.0f;
    const float tankDist = enemy.alive ? Length(enemy.pos - self.pos) : 0.0f;
    const LineOfSight tankLos = enemy.alive
        ? CheckLineOfSight(game, selfId, enemy.pos, false)
        : LineOfSight{};

    oss << "TARGETING (360-degree turret; aim deg: 0=right, 90=down, 180=left, 270=up):\n";
    oss << "- enemy_tank: bearing=" << std::fixed << std::setprecision(1) << tankBearing
        << " deg, dist=" << static_cast<int>(tankDist) << "px, " << DescribeLos("enemy_tank", tankLos) << "\n";
    oss << "- enemy_base: bearing=" << std::fixed << std::setprecision(1) << baseBearing
        << " deg, dist=" << static_cast<int>(baseDist) << "px, " << DescribeLos("enemy_base", baseLos) << "\n";
    oss << "- your current aim=" << std::fixed << std::setprecision(1)
        << AngleDegrees(self.aimAngle) << " deg\n";

    // ---------- 本地战术顾问：360° 清晰射击线 + 最短路径 + 当前最佳指令 ----------
    PathAdvice tankPath;
    if (enemy.alive) {
        tankPath = ComputePathAdvice(game, selfId, enemy.cellX, enemy.cellY, false);
    }
    PathAdvice basePath;
    if (baseAlive) {
        basePath = ComputePathAdvice(game, selfId, enemyBaseX, enemyBaseY, true);
    }

    float shotAngle = 0.0f;
    RayKind shotKind = RayKind::Clear;
    const bool hasShot = FindBestShotAngle(game, selfId, shotAngle, shotKind);
    const bool shotIsBase = (shotKind == RayKind::EnemyBase);

    const int enemyDist = std::abs(enemy.cellX - self.cellX) + std::abs(enemy.cellY - self.cellY);
    const bool lowHp = self.hp * 2 <= self.maxHp;
    const bool skillReady = self.skillCooldown <= 0.0f && self.alive;

    bool skillUseful = false;
    switch (self.type) {
        case TankType::Striker:
            skillUseful = enemy.alive && (hasShot || enemyDist <= 6);
            break;
        case TankType::Bulwark:
            skillUseful = enemy.alive && (hasShot || enemyDist <= 6 || lowHp);
            break;
        case TankType::Prism:
            skillUseful = hasShot;
            break;
        case TankType::Chrono:
            skillUseful = enemy.alive && lowHp;
            break;
        default:
            break;
    }
    const bool wantSkill = skillReady && skillUseful;
    const std::string skillSuffix = wantSkill ? " skill=true" : (skillReady ? " skill=false" : "");

    oss << "LOCAL TACTICAL ADVISOR (deterministic scout report; you make the final call):\n";
    oss << "- " << DescribeRoute("enemy_tank", tankPath) << "\n";
    oss << "- " << DescribeRoute("enemy_base", basePath) << "\n";
    oss << "- ADVISOR SUGGESTION: ";

    if (hasShot) {
        oss << "aim=" << std::fixed << std::setprecision(1) << AngleDegrees(shotAngle)
            << " shoot=true" << skillSuffix
            << "  (" << (shotIsBase ? "enemy base in line: WIN SHOT NOW"
                                    : "enemy tank in line: aim & fire, you may also move")
            << ", your current aim=" << AngleDegrees(self.aimAngle) << ")\n";
    } else if (baseAlive && basePath.reachable &&
               (!enemy.alive || !tankPath.reachable || basePath.steps <= tankPath.steps)) {
        int nx = self.cellX + DirDx(basePath.firstDir);
        int ny = self.cellY + DirDy(basePath.firstDir);
        float aimDeg = basePath.nextIsBrick
            ? BearingDegrees(self.pos, Tank::CellCenter(nx, ny))
            : AngleDegrees(DirAngle(basePath.firstDir));
        oss << "move=" << DirName(basePath.firstDir) << " aim=" << std::fixed << std::setprecision(1)
            << aimDeg << " shoot=" << (basePath.nextIsBrick ? "true" : "false") << skillSuffix
            << "  (shortest to enemy base, " << basePath.steps << " steps, "
            << (basePath.nextIsBrick ? "dig brick ahead" : "open next cell") << ")\n";
    } else if (tankPath.reachable) {
        int nx = self.cellX + DirDx(tankPath.firstDir);
        int ny = self.cellY + DirDy(tankPath.firstDir);
        float aimDeg = tankPath.nextIsBrick
            ? BearingDegrees(self.pos, Tank::CellCenter(nx, ny))
            : AngleDegrees(DirAngle(tankPath.firstDir));
        oss << "move=" << DirName(tankPath.firstDir) << " aim=" << std::fixed << std::setprecision(1)
            << aimDeg << " shoot=" << (tankPath.nextIsBrick ? "true" : "false") << skillSuffix
            << "  (shortest to enemy tank, " << tankPath.steps << " steps, "
            << (tankPath.nextIsBrick ? "dig brick ahead" : "open next cell") << ")\n";
    } else {
        oss << "no route available, keep moving to open space\n";
    }

    oss << "ACTIVE BULLETS: " << ActiveBulletSummary(game) << "\n";
    oss << "MAP (x 0..24 across, y 0..18 down; row y):\n";
    oss << MapRows(game);
    oss << "Choose your next command. JSON only.";
    return oss.str();
}

std::string ModelAi::BuildRequestBody(const std::string& userPrompt) const {
    std::ostringstream b;
    char tempBuf[32];
    std::snprintf(tempBuf, sizeof(tempBuf), "%.2f", config_.temperature);

    b << "{"
      << "\"model\":\"" << JsonEscape(config_.model) << "\","
      << "\"messages\":["
      << "{\"role\":\"system\",\"content\":\"" << JsonEscape(kSystemPrompt) << "\"},"
      << "{\"role\":\"user\",\"content\":\"" << JsonEscape(userPrompt) << "\"}"
      << "],"
      << "\"temperature\":" << tempBuf << ","
      << "\"max_tokens\":" << config_.maxTokens << ","
      << "\"stream\":false";

    if (config_.jsonMode) {
        b << ",\"response_format\":{\"type\":\"json_object\"}";
    }
    if (config_.disableThinking) {
        b << ",\"thinking\":{\"type\":\"disabled\"}";
    }
    b << "}";
    return b.str();
}

void ModelAi::LaunchRequest(const Game& game, int selfId) {
    const std::string userPrompt = BuildUserPrompt(game, selfId);
    const std::string requestBody = BuildRequestBody(userPrompt);
    const ModelConfig cfg = config_;

    auto state = std::make_shared<RequestState>();
    inflight_ = state;

    try {
        std::thread([state, cfg, requestBody]() {
            HttpResponse resp = HttpPostJson(cfg.baseUrl, cfg.apiKey, requestBody, cfg.timeoutMs);

            std::string content;
            std::string err;
            if (!resp.transportOk) {
                err = resp.error;
            } else if (resp.status != 200) {
                std::string apiMsg;
                ExtractStringField(resp.body, "message", apiMsg);
                if (apiMsg.empty()) {
                    apiMsg = SanitizeAscii(resp.body, 100);
                }
                err = "HTTP " + std::to_string(resp.status) + ": " + SanitizeAscii(apiMsg, 100);
            } else {
                if (!ExtractStringField(resp.body, "content", content)) {
                    err = "unexpected API response: " + SanitizeAscii(resp.body, 100);
                }
            }

            std::lock_guard<std::mutex> lock(state->mtx);
            state->done = true;
            state->ok = err.empty();
            state->httpStatus = resp.status;
            state->content = std::move(content);
            state->error = std::move(err);
        }).detach();
    } catch (const std::exception& e) {
        inflight_.reset();
        lastError_ = std::string("thread start failed: ") + e.what();
        retryCooldown_ = 2.0f;
    }
}

AiDecision ModelAi::Decide(const Game& game, int selfId, float dt) {
    // ---------- 1. 检查上一帧发出的异步请求是否完成 ----------
    if (inflight_) {
        bool done = false;
        bool ok = false;
        std::string content;
        std::string error;
        {
            std::lock_guard<std::mutex> lock(inflight_->mtx);
            done = inflight_->done;
            if (done) {
                ok = inflight_->ok;
                content = inflight_->content;
                error = inflight_->error;
            }
        }

        if (done) {
            inflight_.reset();
            if (ok) {
                AiDecision parsed;
                std::string parseError;
                if (ParseDecisionContent(content, parsed, parseError)) {
                    parsed.source = name_;
                    active_ = parsed;
                    hasActive_ = true;
                    actionTimer_ = config_.actionMs / 1000.0f;
                    launchDelay_ = config_.requestDelayMs / 1000.0f;
                    lastError_.clear();
                    retryCooldown_ = 0.0f;
                    everSucceeded_ = true;
                    ++successCount_;
                } else {
                    lastError_ = parseError;
                    hasActive_ = false;
                    actionTimer_ = 0.0f;
                    retryCooldown_ = 1.5f;
                    ++failureCount_;
                }
            } else {
                lastError_ = SanitizeAscii(error.empty() ? "unknown error" : error, 110);
                hasActive_ = false;
                actionTimer_ = 0.0f;
                retryCooldown_ = 1.5f;
                ++failureCount_;
            }
        }
    }

    // ---------- 2. 计时器 ----------
    if (retryCooldown_ > 0.0f) retryCooldown_ = std::max(0.0f, retryCooldown_ - dt);
    if (launchDelay_ > 0.0f) launchDelay_ = std::max(0.0f, launchDelay_ - dt);
    if (actionTimer_ > 0.0f) actionTimer_ = std::max(0.0f, actionTimer_ - dt);

    // ---------- 3. 流水线式发下一次请求（同一时间只允许一个在途） ----------
    if (!inflight_ && retryCooldown_ <= 0.0f && launchDelay_ <= 0.0f &&
        game.GetResult() == GameResult::Running) {
        LaunchRequest(game, selfId);
    }

    // ---------- 4. 还没有任何模型指令（首次等待 / 连续失败）时，用本地执行器顶上 ----------
    if (!hasActive_) {
        AiDecision fb = fallback_->Decide(game, selfId, dt);
        fb.source = name_;
        if (!lastError_.empty()) {
            fb.reason = "Fallback(RuleAI): " + lastError_ + " | " + fb.reason;
        } else {
            fb.reason = "Executor warm-up: " + fb.reason;
        }
        return fb;
    }

    // ---------- 5. 模型指令持续生效：思考期间不刹车，重复上一条指令 ----------
    AiDecision out = active_;
    bool holding = (actionTimer_ <= 0.0f);
    if (holding) out.reason = active_.reason + " [executor]";

    // ---------- 6. 反射层：360° 瞄准可直射的敌人/敌方基地，并保留模型的移动指令 ----------
    // 模型负责“去哪、打谁”的战略，这里补上即时交火反射，抵消网络延迟；移动与瞄准互相独立。
    const Tank& self = game.GetTank(selfId);
    if (self.alive) {
        float fireAngle = 0.0f;
        RayKind fireKind = RayKind::Clear;
        if (FindBestShotAngle(game, selfId, fireAngle, fireKind)) {
            out.hasAim = true;
            out.aimAngle = fireAngle;
            out.shoot = true;
            // 保留 out.hasMove / out.moveDir：边移动边打
            if (self.skillCooldown <= 0.0f) {
                bool useful = true;
                if (self.type == TankType::Chrono) {
                    useful = (self.hp * 2 <= self.maxHp);   // 回溯只在残血时当作保命
                }
                if (useful) out.useSkill = true;
            }
            out.reason = std::string("Reflex: ") +
                         (fireKind == RayKind::EnemyBase ? "enemy base" : "enemy tank") +
                         " LOS aim=" + std::to_string(static_cast<int>(AngleDegrees(fireAngle))) +
                         " -> 360 fire";
            return out;
        }

        // 没有清晰射击线时：若模型想往某个方向走，且前方是砖墙，自动瞄准那格并破墙
        if (out.hasMove) {
            int fx = self.cellX + DirDx(out.moveDir);
            int fy = self.cellY + DirDy(out.moveDir);
            const Map& map = game.GetMap();
            if (map.InBounds(fx, fy)) {
                Tile ft = map.Get(fx, fy);
                if (ft == Tile::Brick) {
                    out.hasAim = true;
                    out.aimAngle = BearingRadians(self.pos, Tank::CellCenter(fx, fy));
                    out.shoot = true;
                    out.reason += " [reflex aim brick]";
                } else if (!out.hasAim) {
                    out.hasAim = true;
                    out.aimAngle = DirAngle(out.moveDir);
                }
            }
        }

        // 技能使用护栏：模型可以决定放技能，但执行层按坦克类型避免明显浪费
        if (out.useSkill && self.skillCooldown <= 0.0f) {
            float checkAngle = 0.0f;
            RayKind checkKind = RayKind::Clear;
            const bool hasShot = FindBestShotAngle(game, selfId, checkAngle, checkKind);
            const Tank& enemy = game.GetTank(1 - selfId);
            const int enemyDist = std::abs(enemy.cellX - self.cellX) +
                                  std::abs(enemy.cellY - self.cellY);
            const bool lowHp = self.hp * 2 <= self.maxHp;
            bool keep = true;
            switch (self.type) {
                case TankType::Striker:
                    keep = hasShot || (enemy.alive && enemyDist <= 6);
                    break;
                case TankType::Bulwark:
                    keep = hasShot || (enemy.alive && enemyDist <= 6) || lowHp;
                    break;
                case TankType::Prism:
                    keep = hasShot;   // 激光只在有清晰目标时放
                    break;
                case TankType::Chrono:
                    keep = enemy.alive && lowHp;
                    break;
                default:
                    break;
            }
            if (!keep) out.useSkill = false;
        }
    }
    return out;
}

} // namespace tb