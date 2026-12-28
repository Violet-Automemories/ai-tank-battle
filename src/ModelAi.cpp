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
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace tb {

namespace {

const char* kSystemPrompt = R"TXT(You are the commander AI of one tank in a real-time 2D grid battle. Reply with ONLY one valid JSON object, no markdown:
{"move":"up|down|left|right|none","shoot":true|false,"skill":true|false,"reason":"short English, max 12 words"}

EXECUTOR (read carefully)
- Your command is executed immediately, and the local executor keeps repeating your last command while you are thinking, so the tank does NOT stop between replies.
- A reflex layer automatically fires when your current facing already points at the enemy tank, the enemy base, or a brick you are digging, and it triggers your active skill when a shot is available.
- To turn toward a target and shoot, output move=<that direction> and shoot=true in the SAME reply: the tank turns first and then fires in the new facing.
- While you are still waiting for a reply, the local executor drives with a rule-based reflex so the tank never idles.

ACTIVE SKILL
- Each tank has one active skill with a cooldown. The user prompt states YOUR TANK MODEL, SKILL name/effect, and whether it is READY or cooling down.
- Skill effects: RAPID FIRE (2.5s faster shooting), ENERGY SHIELD (3.0s invulnerable), DASH (teleport up to 3 cells forward), PIERCING SHELL (next shot deals 50 damage and pierces walls).
- Set "skill":true when the skill is READY and useful: during a fight, when you have a shot at the enemy tank/base, or when DASH helps close distance along your route. Otherwise set false.
- Never waste PIERCING SHELL on a brick wall or empty lane: save it for a shot at the enemy tank or enemy base. Do not waste RAPID FIRE or ENERGY SHIELD when no enemy is near.

GAME RULES
- Map: 25 columns (x=0..24, left to right) x 19 rows (y=0..18, top to bottom).
- Map symbols: '.' empty, '#' brick wall (one bullet destroys it), 'S' steel wall (interior steel RICOCHETs normal bullets up to 2 times; the perimeter edge absorbs bullets and they do NOT come back), 'B' blue base, 'R' red base. Tanks are not drawn on the map.
- "move": if the tank faces another way it turns in place first; if already facing that way it drives forward one cell (about 0.27s) unless blocked by a wall, a base or the enemy tank. "none" holds position.
- "shoot": fire in the tank's facing direction when reload is ready (each tank has its own fire interval, at most its bullet limit alive). Bullets fly straight and hit the first brick wall, tank or base on the line. A bullet can destroy your own base, so NEVER shoot toward your own base.
- Victory: destroy the enemy tank or enemy base. Defeat: your tank or your base is destroyed. Time limit 180s.

HOW TO WIN
1. If the advisor says you can hit the enemy tank, face it and shoot NOW.
2. If you can hit the enemy base, destroy it NOW (instant win).
3. Otherwise take the shortest route from the advisor; if the next cell is a brick, keep shooting to dig through it.
4. Use your active skill when READY in combat; a good skill often decides a close duel.
5. Never sit still for long. Keep moving toward a target, and avoid facing your own base.)TXT";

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

std::string DescribeRay(const Game& game, int shooterId, Direction d) {
    const Tank& self = game.GetTank(shooterId);
    RayHit hit = TraceRay(game, shooterId, d);
    switch (hit.kind) {
        case RayKind::EnemyTank:
            return "ENEMY TANK at distance " + std::to_string(hit.distance);
        case RayKind::EnemyBase:
            return "ENEMY BASE at distance " + std::to_string(hit.distance) + " (WIN SHOT)";
        case RayKind::OwnBase:
            return "OWN BASE at distance " + std::to_string(hit.distance) + " (DO NOT FIRE!)";
        case RayKind::Brick:
            return "brick wall at distance " + std::to_string(hit.distance) + " (shootable)";
        case RayKind::Steel:
            return "interior steel wall at distance " + std::to_string(hit.distance) +
                   " (bounces normal bullets; edge bullets do not return)";
        default:
            (void)self;
            return "clear to map edge";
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
            << " bullet dir=" << DirName(b.dir)
            << " cell=(" << bx << "," << by << ")";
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

const Direction kDirs[4] = {Direction::Up, Direction::Right,
                            Direction::Down, Direction::Left};

// 反射层：找当前是否能立刻打到敌方基地（优先）或敌方坦克
bool FindBestShot(const Game& game, int selfId, Direction& outDir, RayKind& outKind) {
    bool foundTank = false;
    Direction tankDir = Direction::Up;
    for (int k = 0; k < 4; ++k) {
        RayHit hit = TraceRay(game, selfId, kDirs[k]);
        if (hit.kind == RayKind::EnemyBase) {
            outDir = kDirs[k];
            outKind = RayKind::EnemyBase;
            return true;   // 打基地直接获胜，最高优先级
        }
        if (hit.kind == RayKind::EnemyTank && !foundTank) {
            foundTank = true;
            tankDir = kDirs[k];
        }
    }
    if (foundTank) {
        outDir = tankDir;
        outKind = RayKind::EnemyTank;
        return true;
    }
    return false;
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
        << " facing=" << DirName(self.dir)
        << " moving=" << (self.moving ? "yes" : "no")
        << " hp=" << self.hp << "/" << self.maxHp
        << " alive=" << (self.alive ? "yes" : "no")
        << " reload_ready=" << (reloadReady ? "yes" : "no")
        << " active_bullets=" << ownBullets << "/" << self.CurrentMaxActiveBullets() << "\n";
    oss << "YOUR SKILL: " << selfSpec.skillName << " (" << selfSpec.skillDesc << ")"
        << " status=" << (self.skillCooldown <= 0.0f
                              ? std::string("READY")
                              : ("cooling " + std::to_string(static_cast<int>(self.skillCooldown * 10) / 10.0) + "s"))
        << (self.skillActiveTimer > 0.0f ? " ACTIVE" : "")
        << (self.piercingArmed ? " ARMED" : "") << "\n";

    oss << "ENEMY TANK: " << enemySpec.name << " cell=(" << enemy.cellX << "," << enemy.cellY << ")"
        << " facing=" << DirName(enemy.dir)
        << " moving=" << (enemy.moving ? "yes" : "no")
        << " hp=" << enemy.hp << "/" << enemy.maxHp
        << " alive=" << (enemy.alive ? "yes" : "no")
        << " skill=" << enemySpec.skillName
        << " status=" << (enemy.skillCooldown <= 0.0f ? "READY" : "cooling")
        << (enemy.skillActiveTimer > 0.0f ? " ACTIVE" : "") << "\n";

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

    const Direction dirs[4] = {Direction::Up, Direction::Right, Direction::Down, Direction::Left};

    RayHit selfRays[4];
    RayHit enemyRays[4];
    for (int k = 0; k < 4; ++k) {
        selfRays[k] = TraceRay(game, selfId, dirs[k]);
        enemyRays[k] = TraceRay(game, 1 - selfId, dirs[k]);
    }

    // ---------- 本地战术顾问：射线 + 最短路径 + 当前最佳指令 ----------
    bool canHitTank = false;
    bool canHitBase = false;
    Direction hitTankDir = Direction::Up;
    Direction hitBaseDir = Direction::Up;
    for (int k = 0; k < 4; ++k) {
        if (selfRays[k].kind == RayKind::EnemyTank && !canHitTank) {
            canHitTank = true;
            hitTankDir = dirs[k];
        }
        if (selfRays[k].kind == RayKind::EnemyBase && !canHitBase) {
            canHitBase = true;
            hitBaseDir = dirs[k];
        }
    }

    PathAdvice tankPath;
    if (enemy.alive) {
        tankPath = ComputePathAdvice(game, selfId, enemy.cellX, enemy.cellY, false);
    }
    PathAdvice basePath;
    if (game.IsBaseAlive(enemy.team)) {
        basePath = ComputePathAdvice(game, selfId, enemyBaseX, enemyBaseY, true);
    }

    oss << "LOCAL TACTICAL ADVISOR (deterministic scout report; you make the final call):\n";
    oss << "- your rays: ";
    for (int k = 0; k < 4; ++k) {
        if (k > 0) oss << "; ";
        oss << DirName(dirs[k]) << " -> " << DescribeRay(game, selfId, dirs[k]);
    }
    oss << "\n- enemy rays: ";
    for (int k = 0; k < 4; ++k) {
        if (k > 0) oss << "; ";
        oss << DirName(dirs[k]) << " -> " << DescribeRay(game, 1 - selfId, dirs[k]);
    }
    oss << "\n- " << DescribeRoute("enemy_tank", tankPath) << "\n";
    oss << "- " << DescribeRoute("enemy_base", basePath) << "\n";

    // 给出一个明确的“当下最佳指令”建议，减少模型在长文本里迷失
    const bool skillReady = self.skillCooldown <= 0.0f && self.alive;
    const bool skillForCombat = canHitTank || canHitBase;
    oss << "- ADVISOR SUGGESTION: ";
    std::string skillSuffix = "";
    if (skillReady && skillForCombat) {
        skillSuffix = " skill=true";
    } else if (skillReady && self.type == TankType::Scout && !self.moving &&
               ((tankPath.reachable && tankPath.firstDir == self.dir && tankPath.steps >= 4) ||
                (basePath.reachable && basePath.firstDir == self.dir && basePath.steps >= 4))) {
        skillSuffix = " skill=true";
    }
    if (canHitTank) {
        oss << "move=" << DirName(hitTankDir) << " shoot=true" << skillSuffix
            << "  (enemy tank in line, "
            << (hitTankDir == self.dir ? "already facing, fire now" : "turn then fire") << ")\n";
    } else if (canHitBase) {
        oss << "move=" << DirName(hitBaseDir) << " shoot=true" << skillSuffix
            << "  (enemy base in line, "
            << (hitBaseDir == self.dir ? "already facing, win shot now" : "turn then fire") << ")\n";
    } else if (basePath.reachable && (!tankPath.reachable || basePath.steps <= tankPath.steps)) {
        oss << "move=" << DirName(basePath.firstDir)
            << " shoot=" << (basePath.nextIsBrick ? "true" : "false") << skillSuffix
            << "  (shortest to enemy base, " << basePath.steps << " steps)\n";
    } else if (tankPath.reachable) {
        oss << "move=" << DirName(tankPath.firstDir)
            << " shoot=" << (tankPath.nextIsBrick ? "true" : "false") << skillSuffix
            << "  (shortest to enemy tank, " << tankPath.steps << " steps)\n";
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

    // ---------- 6. 反射层：能直射敌人/敌方基地时，立刻转向并开火 ----------
    // 模型负责“去哪、打谁”的战略，这里补上即时交火反射，抵消网络延迟。
    const Tank& self = game.GetTank(selfId);
    if (self.alive) {
        Direction fireDir = self.dir;
        RayKind fireKind = RayKind::Clear;
        if (FindBestShot(game, selfId, fireDir, fireKind)) {
            out.hasMove = (fireDir != self.dir);
            out.moveDir = fireDir;
            out.shoot = true;
            if (self.skillCooldown <= 0.0f) {
                out.useSkill = true;
            }
            out.reason = std::string("Reflex: ") +
                         (fireKind == RayKind::EnemyBase ? "enemy base" : "enemy tank") +
                         " in line " + DirName(fireDir) + " -> face & fire";
            return out;
        }

        // 没有可打的敌人时，若正在朝砖墙挖掘，则自动补一发
        RayHit hit = TraceRay(game, selfId, self.dir);
        bool digBrick = (hit.kind == RayKind::Brick && out.hasMove && out.moveDir == self.dir);
        if (!out.shoot && digBrick) {
            out.shoot = true;
            out.reason += " [reflex dig]";
        }

        // 技能使用护栏：模型可以决定放技能，但执行层避免明显浪费（例如穿甲弹打砖、空放护盾）
        if (out.useSkill && self.skillCooldown <= 0.0f) {
            Direction fd = self.dir;
            RayKind fk = RayKind::Clear;
            bool hasShot = FindBestShot(game, selfId, fd, fk);
            const Tank& enemy = game.GetTank(1 - selfId);
            int enemyDist = std::abs(enemy.cellX - self.cellX) + std::abs(enemy.cellY - self.cellY);
            bool keep = true;
            switch (self.type) {
                case TankType::Artillery:
                    keep = hasShot;   // 穿甲弹只打坦克/基地
                    break;
                case TankType::Striker:
                case TankType::Guardian:
                    keep = hasShot || (enemy.alive && enemyDist <= 6);
                    break;
                case TankType::Scout:
                    keep = !self.moving;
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