#pragma once

#include "AiController.h"
#include "BattleLogger.h"
#include "Bullet.h"
#include "Map.h"
#include "ModelConfig.h"
#include "Tank.h"
#include "TankTypes.h"

#include <memory>
#include <string>
#include <vector>

namespace tb {

enum class GameMode {
    PlayerVsRule = 0,   // 1: 玩家 vs 规则 AI
    RuleVsRule = 1,     // 2: 规则 AI vs 规则 AI
    PlayerVsModel = 2,  // 3: 玩家 vs 大模型 AI
    ModelVsRule = 3,    // 4: 大模型 AI vs 规则 AI
    ModelVsModel = 4    // 5: 大模型 AI vs 大模型 AI
};

enum class GameResult {
    Running = 0,
    BlueWin,
    RedWin,
    Draw
};

class Game {
public:
    Game(GameMode mode, const std::string& logDir,
         const ModelConfig& modelConfig = ModelConfig(),
         TankType blueType = TankType::Striker,
         TankType redType = TankType::Striker);
    ~Game() = default;

    void Reset(GameMode mode);
    void Step(float dt, const PlayerInput& playerInput);
    void TogglePause();

    // 选择双方坦克类型（开局前设置，Reset 时生效）
    void SetTankTypes(TankType blue, TankType red) {
        tankTypes_[0] = blue;
        tankTypes_[1] = red;
    }
    TankType GetTankType(int tankId) const { return tankTypes_[tankId]; }

    // ---------- 只读查询（供 AI / 渲染 / 测试使用） ----------
    GameMode GetMode() const { return mode_; }
    GameResult GetResult() const { return result_; }
    const std::string& GetResultReason() const { return resultReason_; }
    float GetElapsed() const { return elapsed_; }
    bool IsPaused() const { return paused_; }
    int GetDecisionCount(int tankId) const { return aiDecisionCount_[tankId]; }
    const AiDecision& GetLastDecision(int tankId) const { return lastDecision_[tankId]; }
    bool HasAi(int tankId) const { return ai_[tankId] != nullptr; }
    std::string GetAiName(int tankId) const;
    const ModelConfig& GetModelConfig() const { return modelConfig_; }
    const Map& GetMap() const { return map_; }
    const Tank& GetTank(int tankId) const { return tanks_[tankId]; }
    const BulletPool& GetBullets() const { return bullets_; }
    const std::vector<LaserBeam>& GetLasers() const { return lasers_; }
    const BattleLogger& GetLogger() const { return logger_; }

    static const char* ModeName(GameMode mode);
    static const char* ResultName(GameResult result);

    // AI 需要的战场查询接口
    void GetBaseCell(Team owner, int& outX, int& outY) const;
    bool IsBaseAlive(Team owner) const;

    // 自测用：注入一颗普通子弹并只推进子弹模拟（不推进坦克与 AI）
    bool DebugSpawnBullet(int cellX, int cellY, Vec2 dir, int ownerId);
    void DebugStepBullets(float dt);

private:
    bool TryFire(Tank& t);
    bool TryUseSkill(int tankId);
    void TryFireLaser(Tank& t);
    void ApplyTankHit(Tank& target, int damage, int shooterId, const char* cause);
    void UpdateBullets(float dt);
    void UpdateLasers(float dt);
    void SetResult(GameResult r, const std::string& reason);
    void Log(const std::string& msg);
    std::unique_ptr<IAiController> MakeAi(bool useModel, int tankId, const char* ruleName);

    GameMode mode_ = GameMode::PlayerVsRule;
    ModelConfig modelConfig_;
    Map map_;
    TankType tankTypes_[2] = {TankType::Striker, TankType::Striker};
    Tank tanks_[2];
    BulletPool bullets_;
    std::vector<LaserBeam> lasers_;
    std::unique_ptr<IAiController> ai_[2];

    AiDecision lastDecision_[2];
    AiDecision lastLoggedDecision_[2];
    bool hasLoggedDecision_[2] = {false, false};
    float decisionLogTimer_[2] = {0.0f, 0.0f};
    int aiDecisionCount_[2] = {0, 0};

    BattleLogger logger_;
    float elapsed_ = 0.0f;
    bool paused_ = false;
    GameResult result_ = GameResult::Running;
    std::string resultReason_;
};

} // namespace tb