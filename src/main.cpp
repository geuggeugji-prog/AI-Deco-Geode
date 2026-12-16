#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <map>
#include <set>

using namespace geode::prelude;

struct Theme { ccColor3B glow, edge, core, bg; bool blocks; int shape = 0; int density = 2; };
static Theme const PRESETS[] = {
    {{190,0,25},  {255,60,60},   {25,0,5},  {75,0,12},  true, 0, 3},  // Blood: diamonds
    {{0,110,220}, {80,255,255},  {0,8,28},  {8,30,85},  true, 1, 2},  // Neon: squares
    {{130,0,220}, {230,120,255}, {16,0,30}, {40,0,75},  true, 2, 2},  // Void: pillars
};

static std::string copyOf(std::string const& save, int ch, float scale, int z) {
    std::map<std::string, std::string> kv;
    auto p = utils::string::split(save, ",");
    for (size_t i = 0; i + 1 < p.size(); i += 2) kv[p[i]] = p[i + 1];
    auto mul = [&](char const* k) {
        float v = utils::numFromString<float>(kv[k]).unwrapOr(1.f);
        kv[k] = fmt::format("{:.3f}", v * scale);
    };
    if (kv.contains("128") || kv.contains("129")) { mul("128"); mul("129"); }
    else mul("32");
    kv["21"] = kv["22"] = std::to_string(ch);
    kv["121"] = "1";
    kv["25"] = std::to_string(z);
    if (scale > 1.f) kv["103"] = "1";
    std::string out;
    for (auto const& [k, v] : kv) {
        if (v.empty() || k == "20" || k == "41" || k == "42" || k == "43" || k == "44") continue;
        if (!out.empty()) out += ',';
        out += k + ',' + v;
    }
    return out + ",20,99;";
}

// Everything this mod makes is put on editor layer 99.
static bool isDeco(std::string const& save) {
    return ("," + save + ",").find(",20,99,") != std::string::npos;
}

static void removeDeco(LevelEditorLayer* editor) {
    std::vector<GameObject*> old;
    for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
        if (isDeco(obj->getSaveString(editor))) old.push_back(obj);
    }
    for (auto obj : old) editor->removeObject(obj, true);
}

static std::string block(float x, float y, float sx, float sy, int rot, int ch, int z) {
    return fmt::format("1,1,20,99,2,{:.1f},3,{:.1f},6,{},21,{},22,{},24,-3,25,{},121,1,128,{:.2f},129,{:.2f};",
        x, y, rot, ch, ch, z, sx, sy);
}

static std::string applyTheme(LevelEditorLayer* editor, Theme const& t) {
    removeDeco(editor);
    std::vector<GameObject*> targets;
    for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) targets.push_back(obj);

    std::string result;
    int count = 0;
    float minX = 1e9f, maxX = -1e9f;
    for (auto obj : targets) {
        std::string save = obj->getSaveString(editor);
        auto type = obj->m_objectType;
        bool hazard = type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard;
        bool solid = type == GameObjectType::Solid || type == GameObjectType::Slope;
        if (!hazard && !solid) continue;

        auto parts = utils::string::split(save, ",");
        for (size_t i = 0; i + 1 < parts.size(); i += 2) {
            if (parts[i] != "2") continue;
            float x = utils::numFromString<float>(parts[i + 1]).unwrapOr(0.f);
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
        }
        if (hazard) {
            result += copyOf(save, 900, 1.9f, -60);
            result += copyOf(save, 901, 1.35f, -50);
            result += copyOf(save, 902, 0.6f, 100);
            count++;
        } else if (t.blocks) {
            result += copyOf(save, 903, 1.35f, -70);
            count++;
        }
    }
    if (maxX < minX) return "Place some blocks or spikes first.";

    int step = t.density >= 3 ? 90 : t.density == 2 ? 150 : 240;
    int i = 0;
    for (float x = minX - 150.f; x <= maxX + 300.f && i < 500; x += step, i++) {
        float h = 1.f + (i * 7 % 5) * 0.5f;
        float y = 120.f + (i * 11 % 6) * 30.f;
        if (t.shape == 2) {
            result += block(x, h * 45.f, 1.4f, h * 3.f, 0, 904, -90);
            result += block(x, h * 90.f + 20.f, 1.8f, 0.3f, 0, 901, -80);
        } else {
            int rot = t.shape == 0 ? 45 : 0;
            result += block(x, y, h * 1.5f, h * 1.5f, rot, 904, -90);
            result += block(x, y, h * 0.9f, h * 0.9f, rot, 905, -85);
            result += block(x + step / 2.f, y + 110.f, 0.5f, 0.5f, 45, 901, -80);
        }
    }

    auto color = [&](int ch, ccColor3B c, bool blend) {
        if (auto a = editor->m_effectManager->getColorAction(ch)) {
            a->m_color = a->m_fromColor = a->m_toColor = c;
            a->m_blending = blend;
        }
    };
    color(900, t.glow, true);
    color(901, t.edge, true);
    color(902, t.core, false);
    color(903, t.edge, true);
    color(904, t.glow, false);
    color(905, t.core, false);
    color(1000, t.bg, false);
    color(1001, t.bg, false);
    editor->createObjectsFromString(result, false, true);
    return fmt::format("Done! {} objects + background.", count);
}

static ccColor3B hex(matjson::Value const& v, ccColor3B fallback) {
    return cc3bFromHexString(v.asString().unwrapOr("")).unwrapOr(fallback);
}

static char const* SYSTEM_PROMPT =
    "You are an expert Geometry Dash level decorator. You get the user's request (any language) and the "
    "positions of the level's blocks and spikes. Units: one grid block is 30, y=15 is the ground row. "
    "Design a rich, clearly visible decoration that matches the request across the whole level: background "
    "shapes, structures, outlines, glow, details, and color or pulse triggers where useful. "
    "Reply with only JSON: {\"colors\":[{\"channel\":900,\"hex\":\"#RRGGBB\",\"blend\":true}],"
    "\"objects\":[{\"1\":1,\"2\":300,\"3\":90,\"6\":45,\"21\":900,\"24\":-3,\"25\":-50,\"128\":2,\"129\":2}]}. "
    "Object keys are Geometry Dash save-string keys: 1 object id, 2 x, 3 y, 6 rotation, 21 base color, "
    "22 detail color, 24 z layer (-3 bottom to 7 top), 25 z order, 128 scale x, 129 scale y, 57 group. "
    "Use color channels 900-999, plus 1000 (background) and 1001 (ground). Object ids: 1 block, 8 spike, "
    "and other decoration ids you are sure about. Triggers: 899 color (7,8,9 rgb, 10 seconds, 23 channel), "
    "1006 pulse, 901 move, 1007 alpha, 1346 rotate. Never add portals, orbs, pads or coins. "
    "Use between 100 and 600 objects.";

static bool isTrigger(int id) {
    for (int t : {899, 901, 1006, 1007, 1346, 1520, 2067}) if (id == t) return true;
    return false;
}

// Every decoration-safe object in this game version, read from the game itself.
struct Catalog { std::set<int> ids; std::string text; };

static Catalog const& catalog() {
    static Catalog cat = [] {
        Catalog c;
        auto box = ObjectToolbox::sharedState();
        for (int id = 1; id < 5000; id++) {
            char const* raw = box->intKeyToFrame(id);
            if (!raw || !*raw) continue;
            std::string name = raw;
            bool skip = false;
            for (auto bad : {"portal", "ring", "bump", "pad", "edit_", "Trigger", "trigger", "Coin", "coin",
                             "player", "secret", "boost", "pixel", "Key", "key_"}) {
                if (name.find(bad) != std::string::npos) skip = true;
            }
            if (skip) continue;
            for (auto suffix : {".png", "_001"}) {
                auto pos = name.rfind(suffix);
                if (pos != std::string::npos) name.erase(pos);
            }
            c.ids.insert(id);
            c.text += fmt::format("{}:{};", id, name);
        }
        return c;
    }();
    return cat;
}

static std::string objectGuide() {
    return " Object catalog as id:sprite_name. Use many different objects that fit the theme (at least 25 "
        "kinds), layered back to front; do not rely on plain squares. Only use ids from this catalog or the "
        "listed triggers: " + catalog().text;
}

static bool okChannel(int ch) { return (ch >= 900 && ch <= 999) || ch == 1000 || ch == 1001; }

static std::string buildScene(LevelEditorLayer* editor, matjson::Value const& scene) {
    std::string result;
    int count = 0;
    for (auto const& o : scene["objects"]) {
        if (count >= 1500) break;
        std::map<std::string, std::string> kv;
        for (auto const& v : o) {
            auto k = v.getKey().value_or("");
            if (k.empty() || k.find_first_not_of("0123456789") != std::string::npos) continue;
            std::string val = v.isString() ? v.asString().unwrapOr("")
                : v.isNumber() ? fmt::format("{}", v.asDouble().unwrapOr(0.0))
                : v.isBool() ? std::string(v.asBool().unwrapOr(false) ? "1" : "0") : "";
            if (val.empty() || val.find_first_of(",;") != std::string::npos) continue;
            kv[k] = val;
        }
        if (!kv.contains("1") || !kv.contains("2") || !kv.contains("3")) continue;
        int id = utils::numFromString<int>(kv["1"]).unwrapOr(0);
        if (id <= 0 || (!isTrigger(id) && !catalog().ids.contains(id))) continue;
        for (auto k : {"21", "22", "23"}) {
            if (kv.contains(k) && !okChannel(utils::numFromString<int>(kv[k]).unwrapOr(0))) kv[k] = "900";
        }
        // Keep AI groups away from the groups the user's own level uses.
        for (auto k : {"51", "57"}) {
            if (!kv.contains(k)) continue;
            int g = utils::numFromString<int>(kv[k]).unwrapOr(1);
            kv[k] = std::to_string(9000 + std::abs(g % 900));
        }
        kv["20"] = "99";
        if (!isTrigger(id)) kv["121"] = "1";
        std::string out;
        // The object id has to come first.
        out = "1," + kv["1"];
        for (auto const& [k, v] : kv) if (k != "1") out += "," + k + "," + v;
        result += out + ';';
        count++;
    }
    if (!count) return "AI made no objects. Try again.";

    removeDeco(editor);
    for (auto const& c : scene["colors"]) {
        int ch = c["channel"].asInt().unwrapOr(0);
        if (!okChannel(ch)) continue;
        if (auto a = editor->m_effectManager->getColorAction(ch)) {
            auto col = hex(c["hex"], {255, 255, 255});
            a->m_color = a->m_fromColor = a->m_toColor = col;
            a->m_blending = c["blend"].asBool().unwrapOr(false);
        }
    }
    editor->createObjectsFromString(result, false, true);
    return fmt::format("Done! Added {} objects.", count);
}

static std::string levelSummary(LevelEditorLayer* editor) {
    std::string out;
    int n = 0;
    for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
        if (n >= 500) break;
        auto type = obj->m_objectType;
        bool hazard = type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard;
        bool solid = type == GameObjectType::Solid || type == GameObjectType::Slope;
        if (!hazard && !solid) continue;
        std::string save = obj->getSaveString(editor);
        if (isDeco(save)) continue;
        std::string x = "0", y = "0";
        auto parts = utils::string::split(save, ",");
        for (size_t i = 0; i + 1 < parts.size(); i += 2) {
            if (parts[i] == "2") x = parts[i + 1];
            if (parts[i] == "3") y = parts[i + 1];
        }
        out += fmt::format("{}{},{};", hazard ? 'S' : 'B', x, y);
        n++;
    }
    return out;
}

#include "pieces.hpp"

class DecoPopup : public Popup {
protected:
    LevelEditorLayer* m_editor = nullptr;
    TextInput* m_input = nullptr;
    CCLabelBMFont* m_status = nullptr;
    async::TaskHolder<web::WebResponse> m_request;

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(320.f, 190.f)) return false;
        m_editor = editor;
        this->setTitle("Magic AI Presets");

        char const* names[] = {"Blood", "Neon", "Void"};
        for (int i = 0; i < 3; i++) {
            auto b = CCMenuItemSpriteExtra::create(
                ButtonSprite::create(names[i]), this, menu_selector(DecoPopup::onPreset));
            b->setTag(i);
            m_buttonMenu->addChildAtPosition(b, Anchor::Center, {(i - 1) * 85.f, 35.f});
        }
        m_input = TextInput::create(270.f, "e.g. lava cave with chains");
        m_input->setCommonFilter(CommonFilter::Any);
        m_input->setMaxCharCount(200);
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0.f, -5.f});

        auto gen = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Generate"), this, menu_selector(DecoPopup::onAI));
        m_buttonMenu->addChildAtPosition(gen, Anchor::Center, {0.f, -45.f});

        m_status = CCLabelBMFont::create("", "bigFont.fnt");
        m_status->setScale(0.35f);
        m_mainLayer->addChildAtPosition(m_status, Anchor::Center, {0.f, -75.f});
        return true;
    }

    void onPreset(CCObject* sender) {
        m_request.cancel();
        m_status->setString(applyTheme(m_editor, PRESETS[sender->getTag()]).c_str());
    }

    void onAI(CCObject*) {
        auto key = Mod::get()->getSettingValue<std::string>("gemini-key");
        std::string prompt = m_input->getString();
        if (key.empty()) return m_status->setString("Set API key in mod settings.");
        if (prompt.empty()) return m_status->setString("Type a prompt.");
        if (m_request.isPending()) return;
        m_status->setString("Generating...");

        auto level = levelSummary(m_editor);
        if (level.empty()) return m_status->setString("Place some blocks or spikes first.");
        prompt = "Request: " + prompt + "\nLevel (B=block, S=spike, x,y): " + level;
        auto system = matjson::makeObject({{"parts", std::vector<matjson::Value>{
            matjson::makeObject({{"text", std::string(SYSTEM_PROMPT) + objectGuide()}})}}});
        auto content = matjson::makeObject({{"role", "user"}, {"parts", std::vector<matjson::Value>{
            matjson::makeObject({{"text", prompt}})}}});
        auto body = matjson::makeObject({
            {"systemInstruction", system},
            {"contents", std::vector<matjson::Value>{content}},
            {"generationConfig", matjson::makeObject({{"responseMimeType", "application/json"}})},
        });
        auto req = web::WebRequest();
        req.header("x-goog-api-key", key);
        req.bodyJSON(body);
        auto url = fmt::format("https://generativelanguage.googleapis.com/v1beta/models/{}:generateContent",
            Mod::get()->getSettingValue<std::string>("gemini-model"));

        m_request.spawn(req.post(url),
            [this](web::WebResponse res) {
                if (!res.ok()) {
                    m_status->setString(fmt::format("API error {}", res.code()).c_str());
                    return;
                }
                auto json = res.json().unwrapOrDefault();
                std::string text;
                for (auto const& block : json["candidates"][0]["content"]["parts"]) {
                    text += block["text"].asString().unwrapOr("");
                }
                auto a = text.find('{'), b = text.rfind('}');
                if (a == std::string::npos || b == std::string::npos || b < a) {
                    m_status->setString("Bad AI reply.");
                    return;
                }
                auto parsed = matjson::parse(text.substr(a, b - a + 1));
                if (parsed.isErr()) {
                    m_status->setString("Bad AI reply.");
                    return;
                }
                m_status->setString(buildScene(m_editor, parsed.unwrap()).c_str());
            });
    }

public:
    static DecoPopup* create(LevelEditorLayer* editor) {
        auto p = new DecoPopup;
        if (p->init(editor)) { p->autorelease(); return p; }
        delete p;
        return nullptr;
    }
};

#include "chat.hpp"

class $modify(MagicDecoUI, EditorUI) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto sprite = ButtonSprite::create("Magic AI");
        sprite->setScale(0.55f);
        auto b = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(MagicDecoUI::onMagicDeco));
        auto menu = CCMenu::createWithItem(b);
        auto size = CCDirector::get()->getWinSize();
        menu->setPosition({size.width / 2, size.height - 48.f});
        menu->setID("magic-deco-menu"_spr);
        this->addChild(menu, 100);

        auto piecesSprite = ButtonSprite::create("Pieces");
        piecesSprite->setScale(0.55f);
        auto pieces = CCMenuItemSpriteExtra::create(piecesSprite, this, menu_selector(MagicDecoUI::onPieces));
        auto piecesMenu = CCMenu::createWithItem(pieces);
        piecesMenu->setPosition({size.width / 2 + 105.f, size.height - 48.f});
        piecesMenu->setID("pieces-menu"_spr);
        this->addChild(piecesMenu, 100);
        return true;
    }
    void onPieces(CCObject*) { PiecePopup::create(m_editorLayer, this)->show(); }
    void onMagicDeco(CCObject*) { ChatPopup::create(m_editorLayer)->show(); }
};
