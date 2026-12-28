#pragma once

#include "Types.h"
#include <fstream>
#include <string>

namespace tb {

// 战斗日志：把每一局的关键事件和 AI 决策写入 logs/battle_YYYYMMDD_HHMMSS.log
// 面试时可以拿日志说明"模型/规则决策 -> 动作校验 -> 战斗结果"的完整链路。
class BattleLogger {
public:
    BattleLogger();
    ~BattleLogger();

    void Open(const std::string& logDir);
    void Close();

    void LogEvent(const std::string& event);
    void LogDecision(int tankId, const std::string& source,
                     bool hasMove, Direction moveDir, bool shoot,
                     bool hasAim, float aimAngleRad,
                     const std::string& reason);

    const std::string& FilePath() const { return filePath_; }
    bool IsOpen() const { return out_.is_open(); }

private:
    std::ofstream out_;
    std::string filePath_;
};

} // namespace tb