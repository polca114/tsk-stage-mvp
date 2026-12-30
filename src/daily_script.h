#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace daily {
enum Column : std::size_t {
    Command, Arg1, Arg2, Arg3, Arg4, Arg5, Arg6, Skin,
    SpineAnim, SpineSubAnim, AnimCompType, AnimSpd, WaitType,
    Text, PageCtrl, Voice, WindowType
};
enum class Kind {
    Empty, Label, Dialogue, Bg, Sprite, SpriteOff, CharacterOff,
    Bgm, StopBgm, Se, BgEvent, FadeOut, FadeIn, HideMessageWindow,
    ShowMessageWindow, Wait, EndScenario, Unsupported
};
struct Row {
    std::size_t index = 0;
    std::vector<std::string> cells;
    std::string_view get(Column col) const {
        const auto i = static_cast<std::size_t>(col);
        return i < cells.size() ? std::string_view(cells[i]) : std::string_view{};
    }
    Kind kind() const {
        const auto c = get(Command);
        if (c.empty()) {
            if (!get(Text).empty() || !get(Voice).empty()) return Kind::Dialogue;
            // TSK's character-show rows use an empty command with Arg1 = sprite id,
            // Arg3 = Chara1/Chara2, and the pose/skin in SpineAnim/Skin.
            if (!get(Arg1).empty() && !get(Arg3).empty()) return Kind::Sprite;
            return Kind::Empty;
        }
        if (c.front() == '*') return Kind::Label;
        if (c == "Bg") return Kind::Bg;
        if (c == "Sprite") return Kind::Sprite;
        if (c == "SpriteOff") return Kind::SpriteOff;
        if (c == "CharacterOff") return Kind::CharacterOff;
        if (c == "Bgm") return Kind::Bgm;
        if (c == "StopBgm") return Kind::StopBgm;
        if (c == "Se") return Kind::Se;
        if (c == "BgEvent") return Kind::BgEvent;
        if (c == "FadeOut") return Kind::FadeOut;
        if (c == "FadeIn") return Kind::FadeIn;
        if (c == "HideMessageWindow") return Kind::HideMessageWindow;
        if (c == "ShowMessageWindow") return Kind::ShowMessageWindow;
        if (c == "Wait") return Kind::Wait;
        if (c == "EndScenario") return Kind::EndScenario;
        return Kind::Unsupported;
    }
};
inline float number(std::string_view s, float fallback, float maximum,
                    bool* valid = nullptr) {
    if (valid) *valid = true;
    if (s.empty()) return fallback;
    std::istringstream in{std::string(s)};
    in.imbue(std::locale::classic());
    float v = 0.f;
    if (!(in >> v) || !std::isfinite(v) || v < 0.f || v > maximum) {
        if (valid) *valid = false;
        return fallback;
    }
    in >> std::ws;
    if (!in.eof()) {
        if (valid) *valid = false;
        return fallback;
    }
    return v;
}
inline bool blocksFade(const Row& r) { return r.get(WaitType) != "NoWait"; }

enum class Gate { Running, Page, Timer, Finished };
class Cursor {
    const std::vector<Row>* rows_;
    std::size_t pc_ = 0;
    Gate gate_ = Gate::Running;
    float remaining_ = 0.f;
public:
    explicit Cursor(const std::vector<Row>& rows) : rows_(&rows) {}
    Gate gate() const { return gate_; }
    std::size_t position() const { return pc_; }
    const Row* take() {
        if (gate_ != Gate::Running) return nullptr;
        if (pc_ >= rows_->size()) { finish(); return nullptr; }
        return &(*rows_)[pc_++];
    }
    void page() { if (gate_ == Gate::Running) gate_ = Gate::Page; }
    void wait(float seconds) {
        if (gate_ == Gate::Running && seconds > 0.f) {
            remaining_ = seconds;
            gate_ = Gate::Timer;
        }
    }
    void tick(float dt) {
        if (gate_ != Gate::Timer) return;
        remaining_ -= (std::max)(0.f, dt);
        if (remaining_ <= 0.f) gate_ = Gate::Running;
    }
    void next() { if (gate_ == Gate::Page) gate_ = Gate::Running; }
    void finish() { gate_ = Gate::Finished; remaining_ = 0.f; }
};
} // namespace daily
