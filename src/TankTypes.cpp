#include "TankTypes.h"

namespace tb {

namespace {

const TankSpec kSpecs[TANK_TYPE_COUNT] = {
    // 突击者：4 格血，双管机炮；技能 2.5s 超载速射
    {TankType::Striker, "STRIKER", "RAPID FIRE",      "2.5s ultra-fast fire",        4, 125.0f, 0.40f, 2, 12.0f, 2.5f},
    // 壁垒者：6 格血，重甲慢速；技能 3.0s 镜面壁垒反弹敌方子弹
    {TankType::Bulwark, "BULWARK", "MIRROR BARRIER",  "3s barrier reflects shots",   6,  92.0f, 0.55f, 2, 15.0f, 3.0f},
    // 光棱者：4 格血，单发激光炮；技能 折射激光（2格伤害，钢墙反射最多5次）
    {TankType::Prism,   "PRISM",   "REFRACT LASER",   "2-dmg laser, bounces up to 5", 4, 112.0f, 0.48f, 2, 10.0f, 0.0f},
    // 时隙者：3 格血，高机动；技能 时间回溯（回到 2 秒前位置）
    {TankType::Chrono,  "CHRONO",  "TIME REWIND",     "return to position 2s ago",   3, 140.0f, 0.45f, 2, 12.0f, 0.0f},
};

} // namespace

const TankSpec& GetTankSpec(TankType type) {
    int idx = static_cast<int>(type);
    if (idx < 0 || idx >= TANK_TYPE_COUNT) idx = 0;
    return kSpecs[idx];
}

const TankSpec& GetTankSpecByIndex(int index) {
    if (index < 0 || index >= TANK_TYPE_COUNT) index = 0;
    return kSpecs[index];
}

const char* TankTypeName(TankType type) {
    return GetTankSpec(type).name;
}

} // namespace tb