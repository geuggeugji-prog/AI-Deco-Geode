// In-editor chat: talk, get theme ideas, then apply the proposed decoration.
#pragma once

static std::vector<matjson::Value> s_history;
static matjson::Value s_scene;
static std::string s_lastUser, s_lastReply;

static matjson::Value chatTurn(char const* role, std::string const& text) {
    return matjson::makeObject({{"role", role}, {"parts", std::vector<matjson::Value>{
        matjson::makeObject({{"text", text}})}}});
}

class ChatPopup : public Popup {
protected:
    LevelEditorLayer* m_editor = nullptr;
    TextInput* m_input = nullptr;
    CCLabelTTF* m_user = nullptr;
    CCLabelTTF* m_reply = nullptr;
    async::TaskHolder<web::WebResponse> m_request;
    std::string m_pasted;

    // System font, so Korean shows up too.
    CCLabelTTF* label(float y, float height, ccColor3B color) {
        auto l = CCLabelTTF::create("", "sans-serif", 11.f, CCSize{390.f, height}, kCCTextAlignmentLeft);
        l->setColor(color);
        m_mainLayer->addChildAtPosition(l, Anchor::Center, {0.f, y});
        return l;
    }

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(420.f, 280.f)) return false;
        m_editor = editor;
        this->setTitle("Magic AI");
        m_user = label(95.f, 30.f, {140, 220, 255});
        m_reply = label(5.f, 140.f, {255, 255, 255});

        m_input = TextInput::create(380.f, "Type here, or use Paste for Korean");
        m_input->setCommonFilter(CommonFilter::Any);
        m_input->setMaxCharCount(300);
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0.f, -80.f});

        auto button = [this](char const* name, int tag, float x) {
            auto sprite = ButtonSprite::create(name);
            sprite->setScale(0.65f);
            auto b = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(ChatPopup::onButton));
            b->setTag(tag);
            m_buttonMenu->addChildAtPosition(b, Anchor::Center, {x, -115.f});
        };
        button("Send", 0, -160.f);
        button("Paste", 1, -85.f);
        button("Apply", 2, -5.f);
        button("New", 3, 70.f);
        button("Presets", 4, 155.f);

        m_user->setString(s_lastUser.c_str());
        m_reply->setString(s_lastReply.empty()
            ? "안녕! 어떤 맵을 만들까? \"테마 추천해줘\"라고 해도 돼.\n(한글은 복사한 뒤 Paste를 눌러줘)"
            : s_lastReply.c_str());
        return true;
    }

    void say(std::string const& text) {
        s_lastReply = text;
        m_reply->setString(text.c_str());
    }

    void onButton(CCObject* sender) {
        switch (sender->getTag()) {
            case 0: {
                std::string text = m_pasted.empty() ? std::string(m_input->getString()) : m_pasted;
                this->send(text);
            } break;
            case 1:
                m_pasted = utils::clipboard::read();
                if (m_pasted.size() > 1500) m_pasted.clear();
                m_user->setString(m_pasted.empty() ? "Nothing to paste (or too long)." : m_pasted.c_str());
                break;
            case 2:
                if (!s_scene["objects"].size()) return this->say("아직 적용할 데코가 없어. 먼저 만들어 달라고 해줘.");
                this->say(buildScene(m_editor, s_scene));
                break;
            case 3:
                m_request.cancel();
                s_history.clear();
                s_scene = matjson::Value();
                s_lastUser.clear();
                m_pasted.clear();
                m_user->setString("");
                this->say("새 대화 시작!");
                break;
            case 4: DecoPopup::create(m_editor)->show(); break;
        }
    }

    void send(std::string const& text) {
        auto key = Mod::get()->getSettingValue<std::string>("gemini-key");
        if (key.empty()) return this->say("모드 설정에 Gemini API 키를 넣어줘.");
        if (text.empty()) return this->say("메시지를 입력해줘.");
        if (m_request.isPending()) return;
        s_lastUser = text;
        m_user->setString(text.c_str());
        m_pasted.clear();
        m_input->setString("");
        this->say("생각 중... (1분 넘게 걸릴 수 있어)");

        std::string prompt = std::string(SYSTEM_PROMPT) +
            " You are now chatting. Always answer as JSON with an extra string field \"reply\": a friendly "
            "answer in the user's language, under 350 characters. When the user asks for ideas, offer 3 "
            "distinct map themes in \"reply\" and leave \"objects\" empty. Only fill \"colors\" and "
            "\"objects\" when the user asks you to make or change the decoration; then say in \"reply\" "
            "that they can press Apply. Current level (B=block, S=spike, x,y): " + levelSummary(m_editor) + objectGuide();
        s_history.push_back(chatTurn("user", text));
        while (s_history.size() > 11) s_history.erase(s_history.begin(), s_history.begin() + 2);

        auto body = matjson::makeObject({
            {"systemInstruction", matjson::makeObject({{"parts", std::vector<matjson::Value>{
                matjson::makeObject({{"text", prompt}})}}})},
            {"contents", s_history},
            {"generationConfig", matjson::makeObject({{"responseMimeType", "application/json"}})},
        });
        auto req = web::WebRequest();
        req.header("x-goog-api-key", key);
        req.bodyJSON(body);
        auto url = fmt::format("https://generativelanguage.googleapis.com/v1beta/models/{}:generateContent",
            Mod::get()->getSettingValue<std::string>("gemini-model"));

        m_request.spawn(req.post(url), [this](web::WebResponse res) {
            auto fail = [this](std::string const& msg) {
                if (!s_history.empty()) s_history.pop_back();
                this->say(msg);
            };
            if (!res.ok()) return fail(fmt::format("API 오류 {}. 잠시 뒤 다시 보내줘.", res.code()));
            auto json = res.json().unwrapOrDefault();
            std::string text;
            for (auto const& part : json["candidates"][0]["content"]["parts"]) {
                text += part["text"].asString().unwrapOr("");
            }
            auto parsed = matjson::parse(text);
            if (parsed.isErr()) return fail("답이 끊겼어. 더 짧은 구간으로 다시 요청해줘.");
            auto scene = parsed.unwrap();
            auto reply = scene["reply"].asString().unwrapOr("(no reply)");
            auto n = scene["objects"].size();
            if (n) {
                s_scene = scene;
                reply += fmt::format("\n[{}개 준비됨 - Apply를 눌러]", n);
            }
            s_history.push_back(chatTurn("model", reply));
            this->say(reply);
        });
    }

public:
    static ChatPopup* create(LevelEditorLayer* editor) {
        auto p = new ChatPopup;
        if (p->init(editor)) { p->autorelease(); return p; }
        delete p;
        return nullptr;
    }
};
