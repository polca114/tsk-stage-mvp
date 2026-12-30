#pragma once
#include "daily_resources.h"
#include "mf_media_player.h"
#include <memory>

namespace daily {
class Audio {
    struct Effect {
        std::unique_ptr<CMfMediaPlayer> player;
        float age = 0.f;
    };
    Log& log_;
    std::unique_ptr<CMfMediaPlayer> bgm_, voice_;
    fs::path bgmPath_;
    std::vector<Effect> effects_;
    float fadeDuration_ = 0.f, fadeElapsed_ = 0.f;
    double fadeVolume_ = 1.0;
    float voiceAge_ = 0.f;
    std::unique_ptr<CMfMediaPlayer> start(const fs::path& p) {
        if (p.empty()) return {};
        auto player = std::make_unique<CMfMediaPlayer>();
        if (!player->play(p.c_str())) {
            log_.write("Audio play failed: " + utf8(p));
            return {};
        }
        return player;
    }
public:
    explicit Audio(Log& log) : log_(log) {}
    void bgm(const fs::path& p) {
        if (p.empty()) return;
        if (bgm_ && p == bgmPath_ && fadeDuration_ == 0.f && !bgm_->isEnded()) return;
        stopBgm(0.f);
        bgm_ = start(p);
        if (bgm_) {
            bgmPath_ = p;
            if (!bgm_->setLoop(true)) log_.write("BGM loop setup failed: " + utf8(p));
        }
    }
    void stopBgm(float seconds) {
        if (bgm_ && seconds > 0.f) {
            fadeVolume_ = bgm_->getCurrentVolume();
            if (std::isfinite(fadeVolume_) && fadeVolume_ >= 0.0 && fadeVolume_ <= 1.0) {
                fadeDuration_ = seconds; fadeElapsed_ = 0.f; return;
            }
            log_.write("BGM volume outside [0,1]; stopping without fade");
        }
        bgm_.reset(); bgmPath_.clear(); fadeDuration_ = fadeElapsed_ = 0.f;
    }
    void se(const fs::path& p) {
        auto player = start(p);
        if (!player) return;
        if (effects_.size() >= 16) {
            log_.write("SE limit reached; dropping oldest sound");
            effects_.erase(effects_.begin());
        }
        effects_.push_back(Effect{std::move(player), 0.f});
    }
    void voice(const fs::path& p) {
        voice_.reset(); voiceAge_ = 0.f;
        voice_ = start(p);
    }
    bool voiceEnded() {
        return !voice_ || (voiceAge_ >= .5f && voice_->isEnded());
    }
    void update(float dt) {
        if (voice_) {
            voiceAge_ += dt;
            if (voiceAge_ > 120.f) {
                log_.write("Voice timeout; releasing channel");
                voice_.reset();
            }
        }
        if (bgm_ && fadeDuration_ > 0.f) {
            fadeElapsed_ += dt;
            const float t = (std::min)(1.f, fadeElapsed_ / fadeDuration_);
            if (t >= 1.f || !bgm_->setCurrentVolume(fadeVolume_ * (1.0 - t))) stopBgm(0.f);
        }
        for (auto& e : effects_) e.age += dt;
        effects_.erase(std::remove_if(effects_.begin(), effects_.end(), [](Effect& e) {
            return e.age > 120.f || (e.age >= .5f && e.player->isEnded());
        }), effects_.end());
    }
    void stopAll() {
        voice_.reset(); effects_.clear(); stopBgm(0.f);
    }
};
} // namespace daily
