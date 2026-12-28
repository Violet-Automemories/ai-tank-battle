#include "BattleLogger.h"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

#ifdef _WIN32
#include <direct.h>
#endif

namespace tb {

BattleLogger::BattleLogger() = default;

BattleLogger::~BattleLogger() {
    Close();
}

void BattleLogger::Open(const std::string& logDir) {
    Close();

    if (!logDir.empty()) {
#ifdef _WIN32
        _mkdir(logDir.c_str());
#else
        (void)logDir;
#endif
    }

    std::time_t now = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                       .count() %
                   1000;

    std::ostringstream name;
    name << logDir << "/battle_"
         << std::put_time(&tmv, "%Y%m%d_%H%M%S")
         << "_" << std::setw(3) << std::setfill('0') << ms << ".log";
    filePath_ = name.str();

    out_.open(filePath_, std::ios::out | std::ios::trunc);
    if (out_.is_open()) {
        out_ << "# AI Tank Battle battle log\n";
        out_ << "# format: [elapsed_sec] [TAG] detail\n";
        out_.flush();
    }
}

void BattleLogger::Close() {
    if (out_.is_open()) {
        out_.flush();
        out_.close();
    }
}

void BattleLogger::LogEvent(const std::string& event) {
    if (!out_.is_open()) return;
    out_ << event << "\n";
    out_.flush();
}

void BattleLogger::LogDecision(int tankId, const std::string& source,
                               bool hasMove, Direction moveDir, bool shoot,
                               bool hasAim, float aimAngleRad,
                               const std::string& reason) {
    if (!out_.is_open()) return;
    std::ostringstream line;
    line << "[DECISION] tank=" << tankId
         << " source=" << source
         << " move=" << (hasMove ? DirName(moveDir) : "None");
    if (hasAim) {
        line << " aim=" << std::fixed << std::setprecision(1) << AngleDegrees(aimAngleRad);
    }
    line << " shoot=" << (shoot ? 1 : 0)
         << " reason=\"" << reason << "\"\n";
    out_ << line.str();
    out_.flush();
}

} // namespace tb