#pragma once

#include "AiController.h"
#include "ModelConfig.h"

#include <memory>
#include <string>

namespace tb {

class RuleAi;

// 大模型 AI：实现 IAiController。
// - 把战场状态压缩成文本快照（含 360° 方位、遮挡、格子血量与技能状态），异步调用 OpenAI 兼容的 /chat/completions 接口；
// - 模型返回 JSON 指令 {"move","aim","shoot","skill","reason"}，Game 主循环完全不用感知网络逻辑；
// - 反射层保留模型移动指令的同时自动 360° 瞄准开火；网络超时 / 解析失败时自动退回 RuleAi，保证游戏不会卡死。
class ModelAi : public IAiController {
public:
    ModelAi(std::string name, int selfId, ModelConfig config, std::string fallbackName);
    ~ModelAi() override;

    AiDecision Decide(const Game& game, int selfId, float dt) override;
    const std::string& Name() const override { return name_; }
    void Reset() override;

    int SuccessCount() const { return successCount_; }
    int FailureCount() const { return failureCount_; }

private:
    struct RequestState;

    void LaunchRequest(const Game& game, int selfId);
    std::string BuildUserPrompt(const Game& game, int selfId) const;
    std::string BuildRequestBody(const std::string& userPrompt) const;

    std::string name_;
    ModelConfig config_;
    std::unique_ptr<RuleAi> fallback_;

    std::shared_ptr<RequestState> inflight_;

    AiDecision active_;
    bool hasActive_ = false;
    float actionTimer_ = 0.0f;    // 当前模型指令还剩多少秒
    float launchDelay_ = 0.0f;    // 指令生效后延迟多久抓取下一张快照
    float retryCooldown_ = 0.0f;  // 出错后的重试间隔

    std::string lastError_;
    bool everSucceeded_ = false;
    int successCount_ = 0;
    int failureCount_ = 0;
};

} // namespace tb