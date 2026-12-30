#pragma once
#include "daily_script.h"
#include "win_text.h"
#include "deps/nlohmann/json.hpp"
#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace daily {
namespace fs = std::filesystem;
using Json = nlohmann::json;

inline std::string utf8(const fs::path& p) {
    return win_text::NarrowUtf8(p.wstring());
}
inline fs::path pathOf(std::string_view s) {
    return fs::path(win_text::WidenUtf8(std::string(s)));
}
inline std::wstring lower(std::wstring s) {
    // Asset identifiers use ASCII case folding; non-ASCII stays exact.
    for (auto& c : s) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
    return s;
}
inline bool ends(std::wstring s, std::wstring suffix) {
    s = lower(std::move(s)); suffix = lower(std::move(suffix));
    return s.size() >= suffix.size() &&
        s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}
inline bool regular(const fs::path& p) {
    std::error_code ec; return fs::is_regular_file(p, ec);
}
inline bool directory(const fs::path& p) {
    std::error_code ec; return fs::is_directory(p, ec);
}
inline Json readJson(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("Cannot open " + utf8(p));
    return Json::parse(f);
}
class Log {
    std::ofstream file_;
    std::size_t chapter_ = 0;
public:
    explicit Log(std::size_t chapter)
        : file_(fs::path(L"daily_stage.log"), std::ios::app), chapter_(chapter) {
        write("BEGIN chapter");
    }
    void write(const std::string& s) {
        const std::string line = "[grid " + std::to_string(chapter_) + "] " + s + "\n";
        if (file_) { file_ << line; file_.flush(); }
        ::OutputDebugStringA(line.c_str());
    }
    void row(const Row& r, const std::string& s) {
        write("row " + std::to_string(r.index) + ": " + s + " | " +
              Json(r.cells).dump(-1, ' ', false, Json::error_handler_t::replace));
    }
};
inline bool flag(const Json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end()) return false;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_number()) return *it != 0;
    if (it->is_string()) return *it == "1" || *it == "true";
    return false;
}
inline std::vector<Row> loadRows(const fs::path& file, std::size_t chapter, Log& log) {
    const auto book = readJson(file);
    const auto& grids = book.at("importGridList");
    if (!grids.is_array() || grids.empty() || chapter >= grids.size())
        throw std::runtime_error("Expected scene grids and a valid chapter");
    const auto& rows = grids.at(chapter).at("rows");
    if (!rows.is_array()) throw std::runtime_error("rows is not an array");
    std::vector<Row> result;
    // Original parser and supplied sample both use row zero as column header.
    if (!rows.empty()) {
        const auto& h = rows.at(0).at("strings");
        if (!h.is_array() || h.size() <= Voice ||
            h.at(Command) != "Command" || h.at(Arg6) != "Arg6" ||
            h.at(SpineAnim) != "SpineAnim" || h.at(Text) != "Text" ||
            h.at(Voice) != "Voice")
            throw std::runtime_error("Unexpected scenario header");
    }
    for (std::size_t i = 1; i < rows.size(); ++i) {
        const auto& j = rows.at(i);
        if (!j.is_object()) { log.write("Malformed row " + std::to_string(i)); continue; }
        if (flag(j, "isEmpty") || flag(j, "isCommentOut")) continue;
        auto it = j.find("strings");
        if (it == j.end() || !it->is_array()) {
            log.write("Missing strings at row " + std::to_string(i)); continue;
        }
        Row r; r.index = i;
        auto idx = j.find("rowIndex");
        if (idx != j.end() && idx->is_number_unsigned())
            r.index = idx->get<std::size_t>();
        else if (idx != j.end() && idx->is_number_integer() && idx->get<long long>() >= 0)
            r.index = idx->get<std::size_t>();
        for (const auto& cell : *it) {
            if (cell.is_string()) r.cells.push_back(cell.get<std::string>());
            else if (cell.is_null()) r.cells.emplace_back();
            else r.cells.push_back(cell.dump());
        }
        if (r.kind() != Kind::Empty) result.push_back(std::move(r));
    }
    log.write("Loaded " + std::to_string(result.size()) + " executable/label rows from " + utf8(file));
    return result;
}
struct Layout {
    fs::path game, assets, scenario, voice;
    std::wstring id;
    std::wstring atlasExt = L".atlas", skelExt = L".skel",
                 voiceExt = L".m4a", scenarioExt = L".json";
    static Layout from(const std::wstring& selected, Log& log) {
        Layout l;
        fs::path p = fs::absolute(fs::path(selected)).lexically_normal();
        while (!p.has_filename() && p.has_relative_path()) p = p.parent_path();
        const auto name = p.filename().wstring();
        if (name.size() <= 3 || lower(name.substr(0, 3)) != L"st_")
            throw std::runtime_error("Select AssetBundles/Stills/st_<ID>");
        l.id = name.substr(3);
        if (lower(p.parent_path().filename().wstring()) != L"stills" ||
            lower(p.parent_path().parent_path().filename().wstring()) != L"assetbundles")
            throw std::runtime_error("Expected AssetBundles/Stills/st_<ID>");
        l.assets = p.parent_path().parent_path();
        l.game = l.assets.parent_path();
        if (regular(fs::path(L"setting.txt"))) {
            try {
                const auto j = readJson(fs::path(L"setting.txt"));
                const auto& e = j.at("extensions");
                auto ext = [&](const char* key, std::wstring& dest) {
                    auto i = e.find(key);
                    if (i != e.end() && i->is_string()) {
                        auto v = win_text::WidenUtf8(i->get<std::string>());
                        if (!v.empty() && v.front() == L'.' &&
                            v.find_first_of(L"/\\") == std::wstring::npos) dest = v;
                    }
                };
                ext("atlas", l.atlasExt); ext("skel", l.skelExt);
                ext("voice", l.voiceExt); ext("sceneText", l.scenarioExt);
            } catch (const std::exception& e) { log.write(std::string("Settings: ") + e.what()); }
        }
        const auto suffix = lower(l.scenarioExt).rfind(L".book", 0) == 0
            ? l.scenarioExt : L".book" + l.scenarioExt;
        l.scenario = l.game / L"Adventure" / L"ImportChara" /
            (L"CharaScenario" + l.id + suffix);
        const auto voiceRoot = l.assets / L"Sound" / L"Voice" / L"ImportChara";
        l.voice = voiceRoot / l.id;
        if (!directory(l.voice) && directory(voiceRoot)) {
            std::vector<fs::path> matches;
            std::error_code ec;
            fs::directory_iterator it(voiceRoot, fs::directory_options::skip_permission_denied, ec), end;
            while (it != end && !ec) {
                if (directory(it->path()) &&
                    it->path().filename().wstring().find(l.id) != std::wstring::npos)
                    matches.push_back(it->path());
                it.increment(ec);
            }
            if (matches.size() == 1) l.voice = matches.front();
            else if (matches.size() > 1) log.write("Ambiguous voice directory; use voices aliases");
        }
        return l;
    }
};
class FileIndex {
    fs::path root_;
    std::vector<fs::path> files_;
    bool scanned_ = false;
public:
    explicit FileIndex(fs::path root) : root_(std::move(root)) {}
    const std::vector<fs::path>& files() {
        if (scanned_) return files_;
        scanned_ = true;
        if (!directory(root_)) return files_;
        std::error_code ec;
        fs::recursive_directory_iterator it(root_, fs::directory_options::skip_permission_denied, ec), end;
        while (it != end && !ec) {
            std::error_code typeError;
            if (it->is_regular_file(typeError)) files_.push_back(it->path());
            it.increment(ec);
        }
        std::sort(files_.begin(), files_.end());
        return files_;
    }
};
inline bool nameMatches(const fs::path& p, const std::wstring& key) {
    return lower(p.filename().wstring()) == key || lower(p.stem().wstring()) == key;
}
inline bool imageFile(const fs::path& p) {
    const auto e = lower(p.extension().wstring());
    return e == L".png" || e == L".jpg" || e == L".jpeg" || e == L".bmp" ||
           e == L".tga" || e == L".psd" || e == L".gif";
}
inline bool audioFile(const fs::path& p) {
    const auto e = lower(p.extension().wstring());
    return e == L".m4a" || e == L".aac" || e == L".mp3" || e == L".wav" ||
           e == L".wma" || e == L".mp4" || e == L".flac" || e == L".ogg";
}
struct SpineFiles {
    fs::path atlas, skel;
    bool binary = true;
};
struct SpriteSpec {
    enum class Type { Spine, Image, Title };
    Type type = Type::Spine;
    SpineFiles spine;
    fs::path image;
    std::optional<float> x;
    float y = 0.f, scale = 1.f;
    int layer = 20;
    std::string animation;
};
class Resources {
    Layout layout_;
    Log& log_;
    Json config_ = Json::object();
    FileIndex bg_, hq_, still_, adventure_, bgm_, se_, voice_, sound_;
    fs::path mappedPath(const Json& v) const {
        if (!v.is_string()) return {};
        const auto p = pathOf(v.get<std::string>());
        return p.is_absolute() ? p : layout_.assets / p;
    }
    const Json* alias(const char* group, std::string_view id) const {
        auto g = config_.find(group);
        if (g == config_.end() || !g->is_object()) return nullptr;
        auto i = g->find(std::string(id));
        return i == g->end() ? nullptr : &*i;
    }
    fs::path unique(std::vector<fs::path> matches, std::string_view id) {
        std::sort(matches.begin(), matches.end());
        matches.erase(std::unique(matches.begin(), matches.end()), matches.end());
        if (matches.size() == 1) return matches.front();
        if (matches.size() > 1) {
            log_.write("Ambiguous asset " + std::string(id) + " (" +
                       std::to_string(matches.size()) + " matches); configure daily_assets.json");
            for (const auto& p : matches) log_.write("  " + utf8(p));
        }
        return {};
    }
    template<class Filter>
    std::vector<fs::path> matching(FileIndex& index, std::string_view id, Filter filter) {
        const auto key = lower(pathOf(id).filename().wstring());
        std::vector<fs::path> matches;
        if (key.empty()) return matches;
        for (const auto& p : index.files())
            if (filter(p) && nameMatches(p, key)) matches.push_back(p);
        return matches;
    }
    template<class Filter>
    fs::path asset(const char* group, std::string_view id, FileIndex& primary,
                   FileIndex* fallback, Filter filter) {
        if (id.empty()) return {};
        if (auto v = alias(group, id)) {
            auto p = mappedPath(*v);
            if (regular(p)) return p;
            log_.write("Invalid configured asset " + std::string(id) + ": " + utf8(p));
            return {};
        }
        auto m = matching(primary, id, filter);
        if (m.empty() && fallback) m = matching(*fallback, id, filter);
        return unique(std::move(m), id);
    }
    bool binaryFor(const fs::path& p) const {
        const auto name = lower(p.filename().wstring());
        return name.find(L".skel") != std::wstring::npos ||
               name.find(L".bin") != std::wstring::npos ||
               name.find(L".bytes") != std::wstring::npos;
    }
    std::optional<SpineFiles> pair(const std::vector<fs::path>& files,
                                   std::string_view id, bool filterById) {
        const auto key = lower(pathOf(id).filename().wstring());
        std::vector<fs::path> a, s;
        for (const auto& p : files) {
            const auto name = p.filename().wstring();
            const bool isA = ends(name, layout_.atlasExt);
            const bool isS = ends(name, layout_.skelExt);
            if (!isA && !isS) continue;
            const bool useA = isA && (!isS || layout_.atlasExt.size() > layout_.skelExt.size());
            const auto& ext = useA ? layout_.atlasExt : layout_.skelExt;
            bool match = !filterById || lower(name.substr(0, name.size() - ext.size())) == key;
            if (!match) {
                // Allow an exact matching character directory above nested files.
                for (auto parent = p.parent_path(); !parent.empty();) {
                    if (lower(parent.filename().wstring()) == key) { match = true; break; }
                    auto next = parent.parent_path();
                    if (next == parent) break;
                    parent = std::move(next);
                }
            }
            if (match) (useA ? a : s).push_back(p);
        }
        if (a.size() == 1 && s.size() == 1) {
            if (a.front().parent_path() == s.front().parent_path())
                return SpineFiles{a.front(), s.front(), binaryFor(s.front())};
            log_.write("Spine files in different directories; configure explicit atlas/skel for " + std::string(id));
            return std::nullopt;
        }
        if (!a.empty() || !s.empty()) {
            log_.write("Spine pair not unique/complete for " + std::string(id) +
                       " (atlas=" + std::to_string(a.size()) +
                       ", skel=" + std::to_string(s.size()) + ")");
        }
        return std::nullopt;
    }
    static float settingFloat(const Json& j, const char* key, float fallback,
                              float lo, float hi) {
        auto it = j.find(key);
        if (it == j.end() || !it->is_number()) return fallback;
        const float v = it->get<float>();
        return std::isfinite(v) ? (std::clamp)(v, lo, hi) : fallback;
    }
public:
    Resources(Layout layout, Log& log)
        : layout_(std::move(layout)), log_(log),
          bg_(layout_.assets / L"Adventure" / L"BackGrounds"),
          hq_(layout_.assets / L"Characters" / L"HighQuality"),
          still_(layout_.assets / L"Stills"),
          adventure_(layout_.assets / L"Adventure"),
          bgm_(layout_.assets / L"Sound" / L"Bgm"),
          se_(layout_.assets / L"Sound" / L"Se"),
          voice_(layout_.voice), sound_(layout_.assets / L"Sound") {
        auto p = layout_.game / L"daily_assets.json";
        if (!regular(p)) p = fs::path(L"daily_assets.json");
        if (regular(p)) {
            config_ = readJson(p);
            if (!config_.is_object()) throw std::runtime_error("daily_assets.json must be an object");
            log_.write("Using aliases: " + utf8(p));
        }
    }
    fs::path background(std::string_view id) { return asset("backgrounds", id, bg_, nullptr, imageFile); }
    fs::path cgStill(std::string_view id) {
        if (id.empty()) return {};
        const auto name = pathOf(id).filename();
        const auto p = layout_.assets / L"Stills" / name / (name.wstring() + L".png");
        return regular(p) ? p : fs::path{};
    }
    fs::path bgm(std::string_view id) { return asset("bgm", id, bgm_, &sound_, audioFile); }
    fs::path se(std::string_view id) { return asset("se", id, se_, &sound_, audioFile); }
    fs::path voice(std::string_view id) {
        if (id.empty()) return {};
        if (auto v = alias("voices", id)) {
            auto p = mappedPath(*v);
            return regular(p) ? p : fs::path{};
        }
        const auto key = lower(pathOf(id).filename().wstring());
        std::vector<fs::path> preferred, matches;
        for (const auto& p : voice_.files()) {
            const auto n = lower(p.filename().wstring());
            if (n == key || n == key + lower(layout_.voiceExt)) preferred.push_back(p);
            else if (audioFile(p) && nameMatches(p, key)) matches.push_back(p);
        }
        if (!preferred.empty()) return unique(std::move(preferred), id);
        return unique(std::move(matches), id);
    }
    std::optional<SpriteSpec> sprite(std::string_view id) {
        if (id.empty()) return std::nullopt;
        SpriteSpec spec;
        if (id == "Title") { spec.type = SpriteSpec::Type::Title; spec.layer = 100; return spec; }
        if (auto v = alias("sprites", id)) {
            if (!v->is_object()) { log_.write("Sprite alias must be an object"); return std::nullopt; }
            const auto& j = *v;
            const auto kind = j.value("kind", std::string("spine"));
            if (kind == "image") {
                spec.type = SpriteSpec::Type::Image;
                spec.layer = 10;
                auto it = j.find("path");
                if (it == j.end() || !regular(spec.image = mappedPath(*it))) return std::nullopt;
            } else if (kind == "spine") {
                std::optional<SpineFiles> p;
                if (j.contains("atlas") && j.contains("skel")) {
                    auto a = mappedPath(j.at("atlas")), s = mappedPath(j.at("skel"));
                    if (regular(a) && regular(s)) p = SpineFiles{a, s, binaryFor(s)};
                } else if (j.contains("folder")) {
                    FileIndex folder(mappedPath(j.at("folder")));
                    p = pair(folder.files(), id, false);
                }
                if (!p) return std::nullopt;
                spec.spine = *p;
                if (j.contains("binary") && j.at("binary").is_boolean())
                    spec.spine.binary = j.at("binary").get<bool>();
            } else { log_.write("Unsupported sprite alias kind " + kind); return std::nullopt; }
            if (j.contains("x") && j.at("x").is_number())
                spec.x = settingFloat(j, "x", 640.f, -2560.f, 3840.f);
            spec.y = settingFloat(j, "y", 0.f, -1440.f, 1440.f);
            spec.scale = settingFloat(j, "scale", 1.f, .05f, 5.f);
            spec.layer = static_cast<int>(settingFloat(j, "layer", static_cast<float>(spec.layer), -1000.f, 1000.f));
            spec.animation = j.value("animation", std::string{});
            return spec;
        }
        // The sample uses STILL_001 as a non-character sprite.
        const auto key = lower(pathOf(id).filename().wstring());
        if (key.rfind(L"still_", 0) != 0) {
            if (auto p = pair(hq_.files(), id, true)) { spec.spine = *p; return spec; }
        }
        auto m = matching(adventure_, id, imageFile);
        auto n = matching(still_, id, imageFile);
        m.insert(m.end(), n.begin(), n.end());
        auto p = unique(std::move(m), id);
        if (p.empty()) return std::nullopt;
        spec.type = SpriteSpec::Type::Image; spec.image = p; spec.layer = 10;
        return spec;
    }
};
} // namespace daily
