#include "card_motion.hpp"

#include <algorithm>
#include <cmath>

namespace segah {

void CardMotion::Attach(IDCompositionDevice* device, IDCompositionVisual* visual,
                        IDCompositionEffectGroup* effects) {
    device_ = device;
    visual_ = visual;
    effects_ = effects;
}

void CardMotion::BeginShow(int slideDistance, int direction, double durationMs) {
    phase_ = Phase::Showing;
    startTick_ = GetTickCount64();
    slideDistance_ = slideDistance;
    direction_ = direction;
    showDurationMs_ = durationMs;
    alpha_ = 0;
    ApplyFrame(0, slideDistance_);
}

void CardMotion::BeginHide(int startAlpha, int slideDistance, int direction, double durationMs) {
    hideStartAlpha_ = startAlpha;
    slideDistance_ = slideDistance;
    direction_ = direction;
    hideDurationMs_ = durationMs;
    phase_ = Phase::Hiding;
    startTick_ = GetTickCount64();
}

void CardMotion::HideNow() {
    phase_ = Phase::Hidden;
    ApplyFrame(0, 0);
}

void CardMotion::ApplyFrame(int alpha, int offset) {
    if (effects_ == nullptr || visual_ == nullptr || device_ == nullptr) {
        return;
    }
    const int clamped = std::clamp(alpha, 0, 255);
    effects_->SetOpacity(static_cast<float>(clamped) / 255.0F);
    visual_->SetOffsetY(static_cast<float>(direction_ * offset));
    device_->Commit();
    alpha_ = clamped;
}

bool CardMotion::Tick() {
    if (phase_ != Phase::Showing && phase_ != Phase::Hiding) {
        return false;
    }

    const double duration = phase_ == Phase::Showing ? showDurationMs_ : hideDurationMs_;
    const double elapsed = static_cast<double>(GetTickCount64() - startTick_);
    const double t = std::clamp(elapsed / duration, 0.0, 1.0);
    const double eased = 1.0 - std::pow(1.0 - t, 3.0);

    int alpha = 0;
    int offset = 0;
    if (phase_ == Phase::Showing) {
        alpha = static_cast<int>(std::lround(255.0 * eased));
        offset = static_cast<int>(std::lround((1.0 - eased) * slideDistance_));
    } else {
        alpha = static_cast<int>(std::lround(hideStartAlpha_ * (1.0 - eased)));
        offset = static_cast<int>(std::lround(eased * slideDistance_ * 0.6));
    }

    const bool finished = t >= 1.0;
    ApplyFrame(alpha, offset);
    if (finished) {
        phase_ = phase_ == Phase::Showing ? Phase::Shown : Phase::Hidden;
        if (phase_ == Phase::Shown) {
            alpha_ = 255;
        }
    }
    return finished;
}

}
