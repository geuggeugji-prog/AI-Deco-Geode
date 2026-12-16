#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <map>

using namespace geode::prelude;

struct Theme { ccColor3B glow, edge, core, bg; bool blocks; };
static Theme const PRESETS[] = {
    {{70,0,10},  {255,55,65},  {12,0,4},  {35,0,6},  true},  // Blood
    {{0,40,90},  {80,240,255}, {0,5,20},  {4,10,35}, true},  // Neon
    {{50,0,90},  {215,110,255},{10,0,18}, {18,0,30}, true},  // Void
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

static std::string applyTheme(LevelEditorLayer* editor, Theme const& t) {
    std::string result;
    int count = 0;
    for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
        std::string save = obj->getSaveString(editor);
        if (save.find(",21,901") != std::string::npos) return "Already decorated.";
        if (save.find(",121,1") != std::string::npos) continue;
        auto type = obj->m_objectType;
        if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) {
            result += copyOf(save, 900, 1.45f, -60);
            result += copyOf(save, 901, 1.14f, -50);
            result += copyOf(save, 902, 0.58f, 100);
            count++;
        } else if (t.blocks && type == GameObjectType::Solid) {
            result += copyOf(save, 903, 1.12f, -70);
            count++;
        }
    }
    if (!count) return "Nothing to decorate.";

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
    color(1000, t.bg, false);
    color(1001, t.bg, false);
    editor->createObjectsFromString(result, false, true);
    return fmt::format("Decorated {} objects.", count);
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
                "\"bg\":\"#RRGGBB\",\"blocks\":true}. glow and bg must be dark."}})}}});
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
