#pragma once
#include "daily_audio.h"
#include "clst.h"
#include "sfml-spine-cpp/sfml_spine_player.h"
#include <SFML/Graphics.hpp>
#include <cstdint>
#include <memory>

namespace daily {
inline constexpr unsigned StageW = 1280, StageH = 720;
inline constexpr float W = static_cast<float>(StageW), H = static_cast<float>(StageH);
inline bool g_cgHandoff = false;

inline std::wstring cleanText(std::string_view s) {
    auto text = win_text::WidenUtf8(std::string(s));
    const std::wstring emoji = L"<emoji=heart04>";
    for (std::size_t i = 0; (i = text.find(emoji, i)) != std::wstring::npos; ++i)
        text.replace(i, emoji.size(), L"\u2661");
    std::wstring result;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == L'<') {
            auto end = text.find(L'>', i + 1);
            if (end != std::wstring::npos) { i = end + 1; continue; }
        }
        result += text[i++];
    }
    return result;
}
inline sf::String wrapText(const sf::Font& font, const sf::String& input,
                           unsigned size, float width) {
    sf::Text probe(font);
    probe.setCharacterSize(size);
    sf::String line, result;
    for (std::size_t i = 0; i < input.getSize(); ++i) {
        const auto ch = input[i];
        if (ch == U'\r') continue;
        if (ch == U'\n') { result += line; result += sf::String(U'\n'); line.clear(); continue; }
        auto candidate = line;
        candidate += sf::String(ch);
        probe.setString(candidate);
        if (!line.isEmpty() && probe.getLocalBounds().size.x > width) {
            result += line; result += sf::String(U'\n'); line.clear();
        }
        line += sf::String(ch);
    }
    result += line;
    return result;
}
inline void box(sf::RenderTarget& target, float x, float y, float w, float h, sf::Color color) {
    sf::RectangleShape shape({w, h});
    shape.setPosition({x, y}); shape.setFillColor(color); target.draw(shape);
}
inline void fitImage(sf::RenderTarget& target, const sf::Texture& texture,
                     float x, float y, float scale, bool cover) {
    const auto size = texture.getSize();
    if (!size.x || !size.y) return;
    sf::Sprite sprite(texture);
    const float sx = W / static_cast<float>(size.x);
    const float sy = H / static_cast<float>(size.y);
    const float s = (cover ? (std::max)(sx, sy) : (std::min)(sx, sy)) * scale;
    sprite.setOrigin({size.x / 2.f, size.y / 2.f});
    sprite.setScale({s, s}); sprite.setPosition({x, y});
    target.draw(sprite);
}

class Stage {
    struct Item {
        std::string id;
        SpriteSpec spec;
        std::unique_ptr<CSfmlSpinePlayer> spine;
        std::unique_ptr<sf::Texture> image;
    };
    Log log_;
    Layout layout_;
    Resources resources_;
    std::vector<Row> rows_;
    Cursor cursor_;
    Audio audio_;
    sf::RenderWindow window_;
    sf::RenderTexture stage_;
    sf::Font font_;
    std::unique_ptr<sf::Texture> bg_;
    bool bgIsStill_ = false;
    std::vector<Item> items_;
    sf::String title_;
    std::unique_ptr<sf::Text> message_;
    float panelHeight_ = 210.f;
    bool messageVisible_ = true, autoPlay_ = false, finished_ = false;
    float pageAge_ = 0.f;
    std::size_t pageCount_ = 0;
    float fade_ = 0.f, fadeFrom_ = 0.f, fadeTo_ = 0.f,
          fadeDuration_ = 0.f, fadeElapsed_ = 0.f;
    bool fadeSeen_ = false;

    float duration(const Row& r, float fallback) {
        bool valid = true;
        const auto value = number(r.get(Arg6), fallback, 60.f, &valid);
        if (!valid) log_.row(r, "Invalid Arg6 duration; using fallback");
        return value;
    }
    void setBackground(const Row& r) {
        if (r.get(Arg1).empty()) { bg_.reset(); bgIsStill_ = false; return; }
        const auto p = resources_.background(r.get(Arg1));
        if (p.empty()) { log_.row(r, "Background not found; keeping previous"); return; }
        auto texture = std::make_unique<sf::Texture>();
        if (!texture->loadFromFile(p)) { log_.row(r, "Background decode failed: " + utf8(p)); return; }
        texture->setSmooth(true);
        bg_ = std::move(texture);
        bgIsStill_ = false;
    }
    void setCgBackground(const Row& r) {
        const auto p = resources_.cgStill(r.get(Arg1));
        if (p.empty()) { log_.row(r, "CG still not found; keeping previous"); return; }
        auto texture = std::make_unique<sf::Texture>();
        if (!texture->loadFromFile(p)) { log_.row(r, "CG still decode failed: " + utf8(p)); return; }
        texture->setSmooth(true);
        bg_ = std::move(texture);
        bgIsStill_ = true;
    }
    void animation(Item& item, const Row& r) {
        if (!item.spine) return;
        if (!r.get(Skin).empty()) {
            const std::string skin(r.get(Skin));
            item.spine->setSkinByName(skin.c_str());
            const char* current = item.spine->getCurrentSkinName();
            if (!current || skin != current)
                log_.row(r, "Skin not confirmed by player: " + skin);
        }
        std::string name(r.get(SpineAnim));
        if (name.empty() && !item.spec.animation.empty() &&
            !item.spine->getCurrentAnimationName()) name = item.spec.animation;
        if (!name.empty()) {
            const char* current = item.spine->getCurrentAnimationName();
            if (!current || name != current) item.spine->setAnimationByName(name.c_str());
            current = item.spine->getCurrentAnimationName();
            if (!current || name != current)
                log_.row(r, "Animation not confirmed by player: " + name);
        }
        if (!r.get(AnimSpd).empty()) {
            bool valid = true;
            const float speed = number(r.get(AnimSpd), 1.f, 8.f, &valid);
            if (valid) item.spine->setTimeScale(speed);
            else log_.row(r, "Unsupported AnimSpd");
        }
        if (!r.get(SpineSubAnim).empty() || !r.get(AnimCompType).empty())
            log_.row(r, "SubAnim/AnimCompType not implemented by MVP");
    }
    void sprite(const Row& r) {
        const std::string id(r.get(Arg1));
        if (id.empty()) { log_.row(r, "Sprite without Arg1"); return; }
        if (id == "Title") {
            title_ = sf::String(cleanText(r.get(Text)));
            return;
        }
        if (!r.get(Arg2).empty() || !r.get(Arg4).empty() || !r.get(Arg5).empty() ||
            !r.get(Arg6).empty() || (!r.get(Arg3).empty() && r.get(Arg3) != "EffectG"))
            log_.row(r, "Sprite placement/layer arguments not decoded; using aliases/auto layout");
        auto existing = std::find_if(items_.begin(), items_.end(), [&](const Item& i) { return i.id == id; });
        if (existing != items_.end()) { animation(*existing, r); return; }
        auto spec = resources_.sprite(id);
        if (!spec) { log_.row(r, "Sprite resource unresolved; configure daily_assets.json"); return; }
        // TSK character rows use Arg3 as a stage slot.  In the observed 283/284 data,
        // Chara1 is the right-hand position and Chara2 the left-hand position.
        const std::string slot(r.get(Arg3));
        if (slot == "Chara1") spec->x = W * 0.75f;
        else if (slot == "Chara2") spec->x = W * 0.25f;
        else if (slot == "Chara3") spec->x = W * 0.5f;
        Item item; item.id = id; item.spec = *spec;
        if (spec->type == SpriteSpec::Type::Image) {
            item.image = std::make_unique<sf::Texture>();
            if (!item.image->loadFromFile(spec->image)) {
                log_.row(r, "Sprite image decode failed: " + utf8(spec->image)); return;
            }
            item.image->setSmooth(true);
        } else if (spec->type == SpriteSpec::Type::Spine) {
            item.spine = std::make_unique<CSfmlSpinePlayer>();
            const std::vector<std::string> atlas{utf8(spec->spine.atlas)};
            const std::vector<std::string> skel{utf8(spec->spine.skel)};
            if (!item.spine->loadSpineFromFile(atlas, skel, spec->spine.binary)) {
                log_.row(r, "Spine load failed: " + atlas.front() + " / " + skel.front()); return;
            }
            item.spine->setOffset(0.f, 0.f);
            item.spine->setBaseSize(W, H);
            item.spine->resetScale();
            item.spine->setCanvasScale(1.f);
            item.spine->setSkeletonScale(spec->scale);
            if (r.get(SpineAnim).empty() && !spec->animation.empty())
                item.spine->setAnimationByName(spec->animation.c_str());
            animation(item, r);
            item.spine->update(0.f);
        } else { log_.row(r, "Unexpected sprite type"); return; }
        items_.push_back(std::move(item));
        log_.row(r, "Sprite created: " + id);
    }
    void removeSprite(const Row& r, bool charactersOnly) {
        const std::string id(r.get(Arg1));
        if (!charactersOnly && (id.empty() || id == "Title")) title_.clear();
        const auto oldSize = items_.size();
        items_.erase(std::remove_if(items_.begin(), items_.end(), [&](const Item& i) {
            return (!charactersOnly || static_cast<bool>(i.spine)) && (id.empty() || i.id == id);
        }), items_.end());
        if (!id.empty() && id != "Title" && oldSize == items_.size())
            log_.row(r, "SpriteOff/CharacterOff target not present");
    }
    void beginFade(const Row& r, bool out) {
        if (!fadeSeen_ && !out && fade_ == 0.f) fade_ = 1.f;
        fadeSeen_ = true;
        fadeFrom_ = fade_; fadeTo_ = out ? 1.f : 0.f;
        fadeDuration_ = duration(r, .35f); fadeElapsed_ = 0.f;
        if (fadeDuration_ <= 0.f) fade_ = fadeTo_;
        else if (blocksFade(r)) cursor_.wait(fadeDuration_);
    }
    void updateFade(float dt) {
        if (fadeDuration_ <= 0.f) return;
        fadeElapsed_ += dt;
        const float t = (std::min)(1.f, fadeElapsed_ / fadeDuration_);
        fade_ = fadeFrom_ + (fadeTo_ - fadeFrom_) * t;
        if (t >= 1.f) fadeDuration_ = 0.f;
    }
    void dialogue(const Row& r) {
        title_.clear(); // MVP: title is an intro overlay, not a dialogue page.
        std::wstring text;
        if (!r.get(Arg1).empty()) { text = cleanText(r.get(Arg1)); text += L":\n"; }
        text += cleanText(r.get(Text));
        if (text.empty()) text = L"(Voice)";
        const sf::String source(text);
        message_ = std::make_unique<sf::Text>(font_);
        message_->setFillColor(sf::Color::White);
        for (unsigned size = 27; ; --size) {
            message_->setCharacterSize(size);
            message_->setString(wrapText(font_, source, size, W - 100.f));
            if (message_->getLocalBounds().size.y <= 165.f || size == 16) break;
        }
        const auto bounds = message_->getLocalBounds();
        panelHeight_ = (std::clamp)(bounds.size.y + 48.f, 210.f, H - 70.f);
        message_->setPosition({50.f - bounds.position.x, H - panelHeight_ + 20.f - bounds.position.y});
        if (bounds.size.y + 48.f > H - 70.f) log_.row(r, "Very long dialogue may exceed panel");
        pageAge_ = 0.f; ++pageCount_; cursor_.page();
        audio_.voice(fs::path{});
        const auto voicePath = resources_.voice(r.get(Voice));
        if (!r.get(Voice).empty() && voicePath.empty()) log_.row(r, "Voice not found");
        audio_.voice(voicePath);
        if (!r.get(PageCtrl).empty() || !r.get(WindowType).empty())
            log_.row(r, "PageCtrl/WindowType ignored; one row per page");
    }
    void execute(const Row& r) {
        switch (r.kind()) {
        case Kind::Empty: break;
        case Kind::Label: log_.row(r, "Label (linear playback)"); break;
        case Kind::Bg: setBackground(r); break;
        case Kind::Sprite: sprite(r); break;
        case Kind::SpriteOff: removeSprite(r, false); break;
        case Kind::CharacterOff: removeSprite(r, true); break;
        case Kind::BgEvent: g_cgHandoff = true; window_.close(); break;
        case Kind::Bgm: {
            const auto p = resources_.bgm(r.get(Arg1));
            if (p.empty()) log_.row(r, "BGM not found; keeping previous");
            else audio_.bgm(p);
            break;
        }
        case Kind::StopBgm: audio_.stopBgm(duration(r, 0.f)); break;
        case Kind::Se: {
            const auto p = resources_.se(r.get(Arg1));
            if (p.empty()) log_.row(r, "SE not found");
            else audio_.se(p);
            break;
        }
        case Kind::FadeOut: beginFade(r, true); break;
        case Kind::FadeIn: beginFade(r, false); break;
        case Kind::HideMessageWindow: messageVisible_ = false; break;
        case Kind::ShowMessageWindow: messageVisible_ = true; break;
        case Kind::Wait: cursor_.wait(duration(r, 0.f)); break;
        case Kind::Dialogue: dialogue(r); break;
        case Kind::EndScenario: cursor_.finish(); break;
        case Kind::Unsupported: log_.row(r, "Unsupported command; skipped"); break;
        }
    }
    void pump() {
        for (unsigned i = 0; i < 256 && cursor_.gate() == Gate::Running; ++i) {
            const auto* r = cursor_.take();
            if (!r) break;
            try { execute(*r); }
            catch (const std::exception& e) {
                log_.row(*r, std::string("Command failed; skipped: ") + e.what());
            }
        }
        if (cursor_.gate() == Gate::Finished && !finished_) {
            finished_ = true;
            audio_.stopAll();
            log_.write("END chapter");
        }
    }
    void nextPage() {
        if (cursor_.gate() != Gate::Page) return;
        audio_.voice(fs::path{});
        cursor_.next();
    }
    void update(float dt) {
        updateFade(dt);
        audio_.update(dt);
        cursor_.tick(dt);
        if (cursor_.gate() == Gate::Page) {
            pageAge_ += dt;
            if (autoPlay_ && pageAge_ >= 2.f && audio_.voiceEnded()) nextPage();
        }
        pump();
        for (auto& item : items_)
            if (item.spine) item.spine->update((std::min)(dt, .1f));
    }
    void drawItems() {
        std::vector<Item*> order;
        std::size_t n = 0;
        for (auto& item : items_) {
            order.push_back(&item);
            if (item.spine) ++n;
        }
        // Calculate positions from insertion order, independent of draw layer.
        auto autoX = [&](const Item* target) {
            std::size_t i = 0;
            for (const auto& item : items_) {
                if (!item.spine) continue;
                ++i;
                if (&item == target) return W * static_cast<float>(i) / static_cast<float>(n + 1);
            }
            return W / 2.f;
        };
        std::stable_sort(order.begin(), order.end(), [](const Item* a, const Item* b) {
            return a->spec.layer < b->spec.layer;
        });
        for (auto* item : order) {
            if (item->image) {
                fitImage(stage_, *item->image, item->spec.x.value_or(W / 2.f),
                         H / 2.f + item->spec.y, item->spec.scale, false);
            } else if (item->spine) {
                const float x = item->spec.x.value_or(autoX(item));
                // Reuse the wrapper's base transform; prepend a stage-space translation.
                sf::Transform transform;
                transform.translate({x - W / 2.f, item->spec.y});
                transform.combine(item->spine->calculateTransformMatrix(&stage_));
                sf::RenderStates states(transform);
                item->spine->redraw(&stage_, states);
            }
        }
    }
    void draw() {
        stage_.clear(sf::Color::Black);
        if (bg_) fitImage(stage_, *bg_, W / 2.f, H / 2.f, 1.f, !bgIsStill_);
        drawItems();
        if (!title_.isEmpty()) {
            sf::Text text(font_);
            text.setCharacterSize(40);
            text.setString(wrapText(font_, title_, 40, W - 120.f));
            text.setFillColor(sf::Color::White);
            const auto b = text.getLocalBounds();
            box(stage_, 0.f, H / 2.f - b.size.y / 2.f - 22.f, W, b.size.y + 44.f, sf::Color(0, 0, 0, 170));
            text.setPosition({(W - b.size.x) / 2.f - b.position.x,
                              (H - b.size.y) / 2.f - b.position.y});
            stage_.draw(text);
        }
        if (messageVisible_ && message_) {
            box(stage_, 24.f, H - panelHeight_, W - 48.f, panelHeight_ - 12.f, sf::Color(16, 24, 39, 224));
            stage_.draw(*message_);
        }
        if (fade_ > 0.f) {
            const auto alpha = static_cast<std::uint8_t>((std::clamp)(fade_, 0.f, 1.f) * 255.f);
            box(stage_, 0.f, 0.f, W, H, sf::Color(0, 0, 0, alpha));
        }
        stage_.display();
        window_.clear(sf::Color::Black);
        window_.draw(sf::Sprite(stage_.getTexture()));
        // Status remains readable even during a fully black fade.
        box(window_, 0.f, 0.f, W, 34.f, sf::Color(0, 0, 0, 180));
        sf::Text status(font_);
        status.setCharacterSize(17);
        status.setFillColor(sf::Color::White);
        std::string s = "Click / Space: next   A: auto [" + std::string(autoPlay_ ? "ON" : "OFF") +
            "]   Esc: chapters   Page " + std::to_string(pageCount_);
        if (finished_) s += "   |   Finished";
        else if (cursor_.gate() == Gate::Timer) s += "   |   Wait";
        else if (!messageVisible_ && cursor_.gate() == Gate::Page) s += "   |   Hidden page";
        status.setString(sf::String(s));
        status.setPosition({12.f, 5.f});
        window_.draw(status);
        window_.display();
    }
public:
    Stage(const std::wstring& selected, std::size_t chapter)
        : log_(chapter), layout_(Layout::from(selected, log_)),
          resources_(layout_, log_), rows_(loadRows(layout_.scenario, chapter, log_)),
          cursor_(rows_), audio_(log_) {
        if (!font_.openFromFile(clst::GetFontFilePath()))
            throw std::runtime_error("Cannot open configured font");
        const auto desktop = sf::VideoMode::getDesktopMode().size;
        const float scale = (std::min)({1.f, desktop.x * .9f / W, desktop.y * .85f / H});
        const auto width = static_cast<unsigned>((std::max)(1.f, W * scale));
        const auto height = static_cast<unsigned>((std::max)(1.f, H * scale));
        window_.create(sf::VideoMode({width, height}),
                       sf::String("TwinkleStar - Daily " + std::to_string(chapter + 1)),
                       sf::Style::Titlebar | sf::Style::Close);
        window_.setView(sf::View({W / 2.f, H / 2.f}, {W, H}));
        window_.setVerticalSyncEnabled(true);
        window_.setKeyRepeatEnabled(false);
        if (!stage_.resize({StageW, StageH})) throw std::runtime_error("Cannot create stage render texture");
        stage_.setSmooth(true);
    }
    void run() {
        sf::Clock clock;
        pump();
        clock.restart();
        while (window_.isOpen()) {
            window_.handleEvents(
                [&](const sf::Event::Closed&) { window_.close(); },
                [&](const sf::Event::MouseButtonReleased& e) {
                    if (e.button == sf::Mouse::Button::Left) nextPage();
                },
                [&](const sf::Event::KeyPressed& e) {
                    switch (e.scancode) {
                    case sf::Keyboard::Scancode::Escape: window_.close(); break;
                    case sf::Keyboard::Scancode::Space:
                    case sf::Keyboard::Scancode::Right: nextPage(); break;
                    case sf::Keyboard::Scancode::A: autoPlay_ = !autoPlay_; break;
                    default: break;
                    }
                });
            if (!window_.isOpen()) break;
            const float dt = (std::clamp)(clock.restart().asSeconds(), 0.f, .25f);
            update(dt);
            draw();
        }
        audio_.stopAll();
    }
};

inline std::optional<std::size_t> chooseChapter() {
    sf::Font font;
    if (!font.openFromFile(clst::GetFontFilePath()))
        throw std::runtime_error("Cannot open configured font");
    sf::RenderWindow menu(sf::VideoMode({640, 330}), "TwinkleStar - Daily chapters",
                          sf::Style::Titlebar | sf::Style::Close);
    menu.setVerticalSyncEnabled(true);
    menu.setKeyRepeatEnabled(false);
    std::optional<std::size_t> selected;
    sf::Text heading(font); heading.setCharacterSize(24);
    heading.setString("Select daily chapter (1-4)");
    heading.setPosition({28.f, 18.f});
    while (menu.isOpen()) {
        menu.handleEvents(
            [&](const sf::Event::Closed&) { menu.close(); },
            [&](const sf::Event::KeyPressed& e) {
                switch (e.scancode) {
                case sf::Keyboard::Scancode::Num1: selected = 0; break;
                case sf::Keyboard::Scancode::Num2: selected = 1; break;
                case sf::Keyboard::Scancode::Num3: selected = 2; break;
                case sf::Keyboard::Scancode::Num4: selected = 3; break;
                case sf::Keyboard::Scancode::Escape: menu.close(); break;
                default: break;
                }
            },
            [&](const sf::Event::MouseButtonReleased& e) {
                if (e.button != sf::Mouse::Button::Left || e.position.x < 28 || e.position.x >= 612) return;
                for (std::size_t i = 0; i < 4; ++i) {
                    const int y = 65 + static_cast<int>(i) * 57;
                    if (e.position.y >= y && e.position.y < y + 48) selected = i;
                }
            });
        if (selected || !menu.isOpen()) break;
        menu.clear(sf::Color(23, 31, 46));
        menu.draw(heading);
        for (std::size_t i = 0; i < 4; ++i) {
            const float y = 65.f + static_cast<float>(i) * 57.f;
            box(menu, 28.f, y, 584.f, 48.f, sf::Color(48, 66, 88));
            sf::Text label(font);
            label.setCharacterSize(22);
            label.setString(sf::String(std::to_string(i + 1) + "   Daily chapter " +
                                       std::to_string(i + 1) + "  /  grid " + std::to_string(i)));
            label.setPosition({45.f, y + 10.f});
            menu.draw(label);
        }
        menu.display();
    }
    menu.close();
    return selected;
}

// true = handled (daily or cancel); false = continue the unchanged CG path.
inline bool chooseAndRun(const std::wstring& selectedFolder) {
    const int mode = ::MessageBoxW(nullptr,
        L"Yes: Daily stage (chapters 1-4)\nNo: Original CG player\nCancel: Exit",
        L"TwinkleStar Player - Mode", MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
    if (mode == IDNO) return false;
    if (mode != IDYES) return true;
    try {
        while (auto chapter = chooseChapter()) {
            try {
                Stage stage(selectedFolder, *chapter);
                stage.run();
            } catch (const std::exception& e) {
                const auto msg = win_text::WidenUtf8(std::string(e.what()));
                ::MessageBoxW(nullptr, msg.c_str(), L"Daily stage error", MB_OK | MB_ICONERROR);
            }
        }
    } catch (const std::exception& e) {
        const auto msg = win_text::WidenUtf8(std::string(e.what()));
        ::MessageBoxW(nullptr, msg.c_str(), L"Daily stage error", MB_OK | MB_ICONERROR);
    }
    return true;
}
} // namespace daily
