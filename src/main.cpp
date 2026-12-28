#include "Game.h"
#include "Menu.h"
#include "ModelAi.h"
#include "ModelConfig.h"
#include "Renderer.h"
#include "raylib.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

using namespace tb;

namespace {

std::string FindConfigPath(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--config") == 0) {
            return argv[i + 1];
        }
    }
    const char* candidates[] = {
        "config/model.json",
        "../config/model.json",
        "../../config/model.json"
    };
    for (const char* p : candidates) {
        std::ifstream f(p);
        if (f.good()) return p;
    }
    return "config/model.json";
}

void PrintModelConfigSummary(const ModelConfig& cfg) {
    std::printf("model config: %s\n", cfg.sourcePath.c_str());
    if (!cfg.IsUsable()) {
        std::printf("  status: UNAVAILABLE (%s)\n", cfg.error.c_str());
        return;
    }
    std::string masked = "****";
    if (cfg.apiKey.size() > 8) {
        masked = cfg.apiKey.substr(0, 5) + "..." + cfg.apiKey.substr(cfg.apiKey.size() - 4);
    }
    std::printf("  status: OK\n");
    std::printf("  provider: %s\n", cfg.provider.c_str());
    std::printf("  endpoint: %s\n", cfg.baseUrl.c_str());
    std::printf("  model: %s\n", cfg.model.c_str());
    std::printf("  api_key: %s (masked)\n", masked.c_str());
    std::printf("  timeout=%dms action=%dms request_delay=%dms json_mode=%d disable_thinking=%d\n",
                cfg.timeoutMs, cfg.actionMs, cfg.requestDelayMs,
                cfg.jsonMode ? 1 : 0, cfg.disableThinking ? 1 : 0);
}

int RunRuleSelfTest(TankType blueType, TankType redType) {
    Game game(GameMode::RuleVsRule, "logs", ModelConfig(), blueType, redType);
    PlayerInput noInput;

    const float fixedDt = 1.0f / 60.0f;
    int steps = 0;
    const int maxSteps = 60 * 180; // 最多模拟 180 秒

    while (game.GetResult() == GameResult::Running && steps < maxSteps) {
        game.Step(fixedDt, noInput);
        ++steps;
    }

    std::printf("=== Selftest result (RuleAI vs RuleAI) ===\n");
    std::printf("result: %s (%s)\n", Game::ResultName(game.GetResult()),
                game.GetResultReason().c_str());
    std::printf("elapsed: %.2f s  (steps=%d)\n", game.GetElapsed(), steps);
    std::printf("bricks destroyed: %d\n", game.GetMap().BricksDestroyed());
    for (int i = 0; i < 2; ++i) {
        const Tank& t = game.GetTank(i);
        std::printf("tank %d (%s / %s / %s): hp=%d/%d shots=%d hits=%d alive=%d decisions=%d\n",
                    i, TeamName(t.team), TankTypeName(t.type), game.GetAiName(i).c_str(),
                    t.hp, t.maxHp, t.shotsFired, t.hits,
                    t.alive ? 1 : 0, game.GetDecisionCount(i));
    }
    std::printf("log: %s\n", game.GetLogger().FilePath().c_str());
    std::printf("==========================================\n");

    return game.GetResult() == GameResult::Running ? 1 : 0;
}

// 真实调用大模型的端到端自测：实时运行（需要网络）
int RunModelSelfTest(const ModelConfig& cfg, int maxSeconds, GameMode mode,
                     TankType blueType, TankType redType) {
    const char* title = (mode == GameMode::ModelVsModel)
                            ? "DeepSeek(Blue) vs DeepSeek(Red)"
                            : "DeepSeek(Blue) vs RuleAI(Red)";
    std::printf("=== Model selftest: %s ===\n", title);
    std::printf("tanks: blue=%s red=%s\n", TankTypeName(blueType), TankTypeName(redType));
    PrintModelConfigSummary(cfg);
    if (!cfg.IsUsable()) {
        std::printf("Model config unavailable, abort.\n");
        return 2;
    }

    Game game(mode, "logs", cfg, blueType, redType);
    PlayerInput noInput;

    using Clock = std::chrono::steady_clock;
    auto wallStart = Clock::now();
    auto lastPrint = wallStart;
    auto lastStep = wallStart;
    int steps = 0;

    while (game.GetResult() == GameResult::Running) {
        auto now = Clock::now();
        float dt = std::chrono::duration<float>(now - lastStep).count();
        lastStep = now;
        game.Step(dt, noInput);
        ++steps;

        if (now - wallStart >= std::chrono::seconds(maxSeconds)) break;

        if (now - lastPrint >= std::chrono::milliseconds(1000)) {
            lastPrint = now;
            const AiDecision& d0 = game.GetLastDecision(0);
            const Tank& b = game.GetTank(0);
            const Tank& r = game.GetTank(1);
            std::printf("[t=%5.1f] blue_hp=%3d cell=(%2d,%2d) red_hp=%3d cell=(%2d,%2d) | %s: %s\n",
                        std::chrono::duration<float>(now - wallStart).count(),
                        b.hp, b.cellX, b.cellY, r.hp, r.cellX, r.cellY,
                        d0.source.c_str(), d0.reason.c_str());
            std::fflush(stdout);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    std::printf("--- Model selftest finished ---\n");
    std::printf("result: %s (%s)\n", Game::ResultName(game.GetResult()),
                game.GetResultReason().c_str());
    std::printf("elapsed: %.2f s  steps=%d\n", game.GetElapsed(), steps);
    for (int i = 0; i < 2; ++i) {
        const Tank& t = game.GetTank(i);
        std::printf("tank %d (%s / %s / %s): hp=%d/%d shots=%d hits=%d alive=%d decisions=%d\n",
                    i, TeamName(t.team), TankTypeName(t.type), game.GetAiName(i).c_str(),
                    t.hp, t.maxHp, t.shotsFired, t.hits,
                    t.alive ? 1 : 0, game.GetDecisionCount(i));
    }
    const AiDecision& lastBlue = game.GetLastDecision(0);
    std::printf("last blue decision: source=%s move=%s aim=%d shoot=%d skill=%d reason=\"%s\"\n",
                lastBlue.source.c_str(), lastBlue.hasMove ? DirName(lastBlue.moveDir) : "None",
                static_cast<int>(AngleDegrees(lastBlue.aimAngle)),
                lastBlue.shoot ? 1 : 0, lastBlue.useSkill ? 1 : 0, lastBlue.reason.c_str());
    std::printf("log: %s\n", game.GetLogger().FilePath().c_str());
    std::printf("====================================================\n");

    return game.GetResult() == GameResult::Running ? 1 : 0;
}

// 反弹自测（B 方案 + 最多 5 次反弹）：
// 从 (2,10) 向右发射，依次撞内部钢墙 (4,10) 与左边界钢墙 (0,10) 来回弹射，
// 共 5 次方向翻转（dir.x 符号变化），第 6 次撞钢墙时被吸收消失。
int RunBounceSelfTest() {
    Game game(GameMode::RuleVsRule, "logs");
    if (!game.DebugSpawnBullet(2, 10, Vec2{1.0f, 0.0f}, 0)) {
        std::printf("BOUNCE TEST FAIL: cannot spawn bullet\n");
        return 1;
    }

    auto findBullet = [&]() -> const Bullet* {
        for (const auto& b : game.GetBullets().Items()) {
            if (b.active && b.ownerId == 0) return &b;
        }
        return nullptr;
    };

    int bounced = 0;
    int lastSign = 1;
    bool sawLeft = false;
    bool sawRightAfterLeft = false;
    bool stopped = false;

    for (int i = 0; i < 600; ++i) {
        game.DebugStepBullets(1.0f / 60.0f);
        const Bullet* b = findBullet();
        if (!b) {
            stopped = true;
            break;
        }
        int sign = (b->dir.x >= 0.0f) ? 1 : -1;
        if (sign != lastSign) {
            lastSign = sign;
            ++bounced;
            if (sign < 0) sawLeft = true;
            if (sign > 0 && sawLeft) sawRightAfterLeft = true;
        }
    }

    const bool ok = sawLeft && sawRightAfterLeft && bounced == BULLET_MAX_BOUNCES && stopped;
    std::printf("=== Bounce selftest (B: border reflects, max %d bounces) ===\n", BULLET_MAX_BOUNCES);
    std::printf("bounced=%d (expected %d) sawLeft=%d sawRightAfterLeft=%d stopped=%d\n",
                bounced, BULLET_MAX_BOUNCES, sawLeft ? 1 : 0,
                sawRightAfterLeft ? 1 : 0, stopped ? 1 : 0);
    std::printf("log: %s\n", game.GetLogger().FilePath().c_str());
    std::printf("%s\n", ok ? "BOUNCE TEST PASS" : "BOUNCE TEST FAIL");
    std::printf("==========================================================\n");
    return ok ? 0 : 1;
}

PlayerInput ReadPlayerInput(const Game& game) {
    PlayerInput input;
    if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W)) {
        input.hasMove = true;
        input.moveDir = Direction::Up;
    } else if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) {
        input.hasMove = true;
        input.moveDir = Direction::Right;
    } else if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) {
        input.hasMove = true;
        input.moveDir = Direction::Down;
    } else if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) {
        input.hasMove = true;
        input.moveDir = Direction::Left;
    }

    // 鼠标位置（屏幕坐标）换算到地图世界坐标，再换算成 360° 炮塔角度
    const Tank& self = game.GetTank(0);
    Vector2 mouse = GetMousePosition();
    float mx = mouse.x - MAP_ORIGIN_X;
    float my = mouse.y - MAP_ORIGIN_Y;
    input.hasAim = true;
    input.aimAngle = NormalizeAngle(std::atan2(my - self.pos.y, mx - self.pos.x));

    input.shoot = IsMouseButtonDown(MOUSE_LEFT_BUTTON) || IsKeyDown(KEY_SPACE) || IsKeyDown(KEY_J);
    input.skill = IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_E) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON);
    return input;
}

TankType ParseTankTypeArg(int argc, char** argv, const char* flag, TankType fallback) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], flag) == 0) {
            int n = std::atoi(argv[i + 1]);
            if (n >= 1 && n <= TANK_TYPE_COUNT) {
                return static_cast<TankType>(n - 1);
            }
        }
    }
    return fallback;
}

} // namespace

int main(int argc, char** argv) {
    const std::string configPath = FindConfigPath(argc, argv);
    const TankType blueType = ParseTankTypeArg(argc, argv, "--blue-tank", TankType::Striker);
    const TankType redType = ParseTankTypeArg(argc, argv, "--red-tank", TankType::Striker);

    if (argc > 1 && std::strcmp(argv[1], "--selftest") == 0) {
        return RunRuleSelfTest(blueType, redType);
    }

    if (argc > 1 && std::strcmp(argv[1], "--bouncetest") == 0) {
        return RunBounceSelfTest();
    }

    if (argc > 1 && (std::strcmp(argv[1], "--model-selftest") == 0 ||
                     std::strcmp(argv[1], "--model-duel") == 0)) {
        const bool duel = (std::strcmp(argv[1], "--model-duel") == 0);
        int maxSeconds = 45;
        if (argc > 2 && argv[2][0] != '-') {
            maxSeconds = std::atoi(argv[2]);
            if (maxSeconds < 3) maxSeconds = 3;
        }
        ModelConfig cfg = ModelConfig::Load(configPath);
        return RunModelSelfTest(cfg, maxSeconds, duel ? GameMode::ModelVsModel : GameMode::ModelVsRule,
                                blueType, redType);
    }

    if (argc > 1 && std::strcmp(argv[1], "--model-info") == 0) {
        ModelConfig cfg = ModelConfig::Load(configPath);
        PrintModelConfigSummary(cfg);
        return cfg.IsUsable() ? 0 : 2;
    }

    ModelConfig modelCfg = ModelConfig::Load(configPath);

    GameMode initialMode = GameMode::PlayerVsRule;
    bool modeFromCli = false;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--mode") == 0) {
            int m = std::atoi(argv[i + 1]);
            if (m >= 1 && m <= 5) {
                initialMode = static_cast<GameMode>(m - 1);
                modeFromCli = true;
            }
        }
    }
    bool menuShot = false;
    bool gameShot = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--menu-shot") == 0) menuShot = true;
        if (std::strcmp(argv[i], "--game-shot") == 0) gameShot = true;
    }

    InitWindow(SCREEN_W, SCREEN_H, "AI Tank Battle | C++17 + Raylib + DeepSeek");
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);   // 交给游戏自己处理 ESC（返回菜单），不直接关窗口

    Game game(initialMode, "logs", modelCfg, blueType, redType);
    Renderer renderer;
    MenuController menu;
    MenuState menuState;
    menuState.mode = initialMode;
    menuState.blueTank = blueType;
    menuState.redTank = redType;

    // 正常双击启动显示开始界面；带 --mode 参数时直接进对局（方便脚本/演示）
    bool inMenu = !modeFromCli && !gameShot;
    int menuShotFrames = 0;
    int gameShotFrames = 0;

    while (!WindowShouldClose()) {
        if (inMenu) {
            if (menu.Update(menuState)) {
                game.SetTankTypes(menuState.blueTank, menuState.redTank);
                game.Reset(menuState.mode);
                inMenu = false;
            }
            menu.Draw(menuState);
            if (menuShot) {
                ++menuShotFrames;
                if (menuShotFrames >= 3) {
                    TakeScreenshot("menu.png");
                    CloseWindow();
                    return 0;
                }
            }
            continue;
        }

        if (IsKeyPressed(KEY_ESCAPE)) {
            menuState.mode = game.GetMode();
            inMenu = true;
            continue;
        }
        if (IsKeyPressed(KEY_ONE)) {
            game.Reset(GameMode::PlayerVsRule);
        }
        if (IsKeyPressed(KEY_TWO)) {
            game.Reset(GameMode::RuleVsRule);
        }
        if (IsKeyPressed(KEY_THREE)) {
            game.Reset(GameMode::PlayerVsModel);
        }
        if (IsKeyPressed(KEY_FOUR)) {
            game.Reset(GameMode::ModelVsRule);
        }
        if (IsKeyPressed(KEY_FIVE)) {
            game.Reset(GameMode::ModelVsModel);
        }
        if (IsKeyPressed(KEY_R)) {
            game.Reset(game.GetMode());
        }
        if (IsKeyPressed(KEY_P)) {
            game.TogglePause();
        }

        float dt = GetFrameTime();
        game.Step(dt, ReadPlayerInput(game));
        renderer.Draw(game);

        if (gameShot) {
            ++gameShotFrames;
            if (gameShotFrames >= 90) {
                TakeScreenshot("gameshot.png");
                CloseWindow();
                return 0;
            }
        }
    }

    CloseWindow();
    return 0;
}