#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <map>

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
        if (v.empty() || k == "41" || k == "42" || k == "43" || k == "44") continue;
        if (!out.empty()) out += ',';
        out += k + ',' + v;
    }
    return out + ';';
}

// Objects this mod made: no-touch and using channels 900-905.
static bool isDeco(std::string const& save) {
    auto s = "," + save + ",";
    if (s.find(",121,1,") == std::string::npos) return false;
    for (int ch = 900; ch <= 905; ch++) {
        if (s.find(fmt::format(",21,{},", ch)) != std::string::npos) return true;
    }
    return false;
}

static std::string block(float x, float y, float sx, float sy, int rot, int ch, int z) {
    return fmt::format("1,1,2,{:.1f},3,{:.1f},6,{},21,{},22,{},24,-3,25,{},121,1,128,{:.2f},129,{:.2f};",
        x, y, rot, ch, ch, z, sx, sy);
}

static std::string applyTheme(LevelEditorLayer* editor, Theme const& t) {
    std::vector<GameObject*> old, targets;
    for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
        if (isDeco(obj->getSaveString(editor))) old.push_back(obj);
        else targets.push_back(obj);
    }
    for (auto obj : old) editor->removeObject(obj, true);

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

class DecoPopup : public Popup {
protected:
    LevelEditorLayer* m_editor = nullptr;
    TextInput* m_input = nullptr;
    CCLabelBMFont* m_status = nullptr;
    async::TaskHolder<web::WebResponse> m_request;

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(320.f, 190.f)) return false;
        m_editor = editor;
        this->setTitle("AI Deco");

        char const* names[] = {"Blood", "Neon", "Void"};
        for (int i = 0; i < 3; i++) {
            auto b = CCMenuItemSpriteExtra::create(
                ButtonSprite::create(names[i]), this, menu_selector(DecoPopup::onPreset));
            b->setTag(i);
            m_buttonMenu->addChildAtPosition(b, Anchor::Center, {(i - 1) * 85.f, 35.f});
        }
        m_input = TextInput::create(270.f, "Prompt: icy cave, blue");
        m_input->setCommonFilter(CommonFilter::Any);
        m_input->setMaxCharCount(120);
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

        auto system = matjson::makeObject({{"parts", std::vector<matjson::Value>{
            matjson::makeObject({{"text", "You pick a Geometry Dash theme. Reply with only JSON: "
                "{\"glow\":\"#RRGGBB\",\"edge\":\"#RRGGBB\",\"core\":\"#RRGGBB\","
                "\"bg\":\"#RRGGBB\",\"blocks\":true,\"shape\":0,\"density\":2}. "
                "shape: 0 diamonds, 1 squares, 2 pillars. density: 1 to 3. "
                "Match the request with vivid, clearly visible colors."}})}}});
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
                auto j = parsed.unwrap();
                Theme t = PRESETS[0];
                t.glow = hex(j["glow"], t.glow);
                t.edge = hex(j["edge"], t.edge);
                t.core = hex(j["core"], t.core);
                t.bg = hex(j["bg"], t.bg);
                t.blocks = j["blocks"].asBool().unwrapOr(true);
                t.shape = std::clamp<int>(j["shape"].asInt().unwrapOr(0), 0, 2);
                t.density = std::clamp<int>(j["density"].asInt().unwrapOr(2), 1, 3);
                m_status->setString(applyTheme(m_editor, t).c_str());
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

class $modify(DecoPause, EditorPauseLayer) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorPauseLayer::init(editor)) return false;
        auto b = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("AI Deco"), this, menu_selector(DecoPause::onOpen));
        auto menu = CCMenu::createWithItem(b);
        menu->setPosition({CCDirector::get()->getWinSize().width / 2, 25.f});
        this->addChild(menu, 100);
        return true;
    }
    void onOpen(CCObject*) { DecoPopup::create(m_editorLayer)->show(); }
};
