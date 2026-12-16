// "Pieces": save hand-made decoration once, stamp it over the whole layout.
#pragma once

using KV = std::map<std::string, std::string>;

static KV parseObj(std::string const& save) {
    KV kv;
    auto p = utils::string::split(save, ",");
    for (size_t i = 0; i + 1 < p.size(); i += 2) kv[p[i]] = p[i + 1];
    return kv;
}

static float num(KV const& kv, char const* k) {
    auto it = kv.find(k);
    return it == kv.end() ? 0.f : utils::numFromString<float>(it->second).unwrapOr(0.f);
}

static std::string writeObj(KV const& kv) {
    std::string out = "1," + kv.at("1");
    for (auto const& [k, v] : kv) if (k != "1" && !v.empty()) out += "," + k + "," + v;
    return out + ';';
}

static bool isHazardObj(GameObject* o) {
    return o->m_objectType == GameObjectType::Hazard || o->m_objectType == GameObjectType::AnimatedHazard;
}
static bool isSolidObj(GameObject* o) {
    return o->m_objectType == GameObjectType::Solid || o->m_objectType == GameObjectType::Slope;
}

enum class Slot { Block, Spike, Floor, Back };
static char const* slotKey(Slot s) {
    char const* keys[] = {"piece-block", "piece-spike", "piece-floor", "piece-back"};
    return keys[static_cast<int>(s)];
}

static std::string savePiece(LevelEditorLayer* editor, EditorUI* ui, Slot slot) {
    std::vector<GameObject*> sel;
    if (auto arr = ui->getSelectedObjects()) {
        for (auto o : CCArrayExt<GameObject*>(arr)) sel.push_back(o);
    }
    if (sel.empty() && ui->m_selectedObject) sel.push_back(ui->m_selectedObject);
    if (sel.empty()) return "Select your decoration first.";

    bool stamped = slot == Slot::Block || slot == Slot::Spike;
    GameObject* anchor = nullptr;
    KV anchorKv;
    float left = 1e9f;
    for (auto o : sel) {
        auto kv = parseObj(o->getSaveString(editor));
        left = std::min(left, num(kv, "2"));
        bool match = slot == Slot::Block ? isSolidObj(o) : isHazardObj(o);
        // The bottom-left block/spike in the selection is the anchor.
        if (stamped && match && kv["121"] != "1" &&
            (!anchor || num(kv, "3") + num(kv, "2") < num(anchorKv, "3") + num(anchorKv, "2"))) {
            anchor = o;
            anchorKv = kv;
        }
    }
    if (stamped && !anchor) {
        return slot == Slot::Block ? "Select the base block too." : "Select the base spike too.";
    }

    std::string data;
    int count = 0;
    for (auto o : sel) {
        if (o == anchor) continue;
        auto kv = parseObj(o->getSaveString(editor));
        if (!kv.contains("1") || isTrigger(static_cast<int>(num(kv, "1")))) continue;
        kv.erase("20");
        if (stamped) {
            kv["2"] = fmt::format("{:.2f}", num(kv, "2") - num(anchorKv, "2"));
            kv["3"] = fmt::format("{:.2f}", num(kv, "3") - num(anchorKv, "3"));
        } else {
            kv["2"] = fmt::format("{:.2f}", num(kv, "2") - left);
        }
        data += writeObj(kv);
        count++;
    }
    if (!count) return "Nothing but the base was selected.";

    // Remember the colors so the piece looks the same in other levels.
    auto colors = Mod::get()->getSavedValue<matjson::Value>("piece-colors", matjson::Value::object());
    for (auto o : sel) {
        auto kv = parseObj(o->getSaveString(editor));
        for (auto k : {"21", "22"}) {
            int ch = static_cast<int>(num(kv, k));
            if (ch < 1 || ch > 999) continue;
            if (auto a = editor->m_effectManager->getColorAction(ch)) {
                colors[std::to_string(ch)] = matjson::makeObject({
                    {"r", (int)a->m_color.r}, {"g", (int)a->m_color.g}, {"b", (int)a->m_color.b},
                    {"blend", (bool)a->m_blending}});
            }
        }
    }
    Mod::get()->setSavedValue("piece-colors", colors);

    float ar = num(anchorKv, "6");
    std::string header = fmt::format("{:.2f}:{}:{}:", ar,
        static_cast<int>(num(anchorKv, "4")), static_cast<int>(num(anchorKv, "5")));
    auto all = Mod::get()->getSavedValue<std::string>(slotKey(slot), "");
    if (!all.empty()) all += '|';
    all += header + data;
    Mod::get()->setSavedValue<std::string>(slotKey(slot), all);
    return fmt::format("Saved {} objects (variant {}).", count, utils::string::split(all, "|").size());
}

struct Piece { float rot = 0; int fx = 0, fy = 0; std::vector<KV> objs; };

static std::vector<Piece> loadPieces(Slot slot) {
    std::vector<Piece> out;
    auto all = Mod::get()->getSavedValue<std::string>(slotKey(slot), "");
    for (auto const& raw : utils::string::split(all, "|")) {
        auto h = utils::string::split(raw, ":");
        if (h.size() < 4) continue;
        Piece p;
        p.rot = utils::numFromString<float>(h[0]).unwrapOr(0.f);
        p.fx = h[1] == "1";
        p.fy = h[2] == "1";
        // Object strings may contain ':' themselves (text objects).
        auto start = h[0].size() + h[1].size() + h[2].size() + 3;
        for (auto const& o : utils::string::split(raw.substr(start), ";")) {
            auto kv = parseObj(o);
            if (kv.contains("1")) p.objs.push_back(kv);
        }
        if (!p.objs.empty()) out.push_back(p);
    }
    return out;
}

static std::string applyPieces(LevelEditorLayer* editor) {
    auto blocks = loadPieces(Slot::Block), spikes = loadPieces(Slot::Spike);
    auto floors = loadPieces(Slot::Floor), backs = loadPieces(Slot::Back);
    if (blocks.empty() && spikes.empty() && floors.empty() && backs.empty()) return "Save a piece first.";

    removeDeco(editor);
    std::string result;
    int count = 0;
    constexpr int LIMIT = 30000;
    auto add = [&](KV kv) {
        if (count >= LIMIT) return;
        kv["20"] = "99";
        kv["121"] = "1";
        result += writeObj(kv);
        count++;
    };

    float minX = 1e9f, maxX = -1e9f;
    for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
        bool spike = isHazardObj(obj);
        if (!spike && !isSolidObj(obj)) continue;
        auto t = parseObj(obj->getSaveString(editor));
        if (t["121"] == "1") continue;
        float tx = num(t, "2"), ty = num(t, "3");
        minX = std::min(minX, tx);
        maxX = std::max(maxX, tx);
        auto const& list = spike ? spikes : blocks;
        if (list.empty()) continue;
        auto const& p = list[std::abs(static_cast<int>(tx / 30) * 7 + static_cast<int>(ty / 30) * 13) % list.size()];
        bool flipX = (num(t, "4") == 1) != (p.fx == 1);
        bool flipY = (num(t, "5") == 1) != (p.fy == 1);
        float turn = num(t, "6");
        auto rotate = [](float& x, float& y, float deg) {
            float r = deg * 3.14159265f / 180.f, c = std::cos(r), s = std::sin(r);
            float nx = x * c + y * s, ny = -x * s + y * c;
            x = nx;
            y = ny;
        };
        for (auto kv : p.objs) {
            float x = num(kv, "2"), y = num(kv, "3");
            rotate(x, y, -p.rot);
            if (flipX) x = -x;
            if (flipY) y = -y;
            rotate(x, y, turn);
            float r = num(kv, "6") - p.rot;
            if (flipX != flipY) r = -r;
            kv["2"] = fmt::format("{:.2f}", tx + x);
            kv["3"] = fmt::format("{:.2f}", ty + y);
            kv["6"] = fmt::format("{:.2f}", r + turn);
            if (flipX) kv["4"] = num(kv, "4") == 1 ? "0" : "1";
            if (flipY) kv["5"] = num(kv, "5") == 1 ? "0" : "1";
            add(kv);
        }
    }
    if (maxX < minX) return "Make your layout first.";

    for (auto const* list : {&floors, &backs}) {
        if (list->empty()) continue;
        float x = minX - 150.f;
        for (int i = 0; x <= maxX + 300.f && count < LIMIT; i++) {
            auto const& p = (*list)[i % list->size()];
            float width = 0.f;
            for (auto const& o : p.objs) width = std::max(width, num(o, "2"));
            for (auto kv : p.objs) {
                kv["2"] = fmt::format("{:.2f}", x + num(kv, "2"));
                add(kv);
            }
            x += width + 30.f;
        }
    }

    auto colors = Mod::get()->getSavedValue<matjson::Value>("piece-colors", matjson::Value::object());
    for (auto const& c : colors) {
        int ch = utils::numFromString<int>(c.getKey().value_or("")).unwrapOr(0);
        if (ch < 1) continue;
        if (auto a = editor->m_effectManager->getColorAction(ch)) {
            ccColor3B col = {(GLubyte)c["r"].asInt().unwrapOr(255), (GLubyte)c["g"].asInt().unwrapOr(255),
                             (GLubyte)c["b"].asInt().unwrapOr(255)};
            a->m_color = a->m_fromColor = a->m_toColor = col;
            a->m_blending = c["blend"].asBool().unwrapOr(false);
        }
    }
    if (!count) return "No matching blocks or spikes.";
    editor->createObjectsFromString(result, false, true);
    return fmt::format("Done! Added {} objects.", count);
}

class PiecePopup : public Popup {
protected:
    LevelEditorLayer* m_editor = nullptr;
    EditorUI* m_ui = nullptr;
    CCLabelBMFont* m_status = nullptr;

    bool init(LevelEditorLayer* editor, EditorUI* ui) {
        if (!Popup::init(340.f, 210.f)) return false;
        m_editor = editor;
        m_ui = ui;
        this->setTitle("My Pieces");
        auto button = [this](char const* name, int tag, float x, float y) {
            auto sprite = ButtonSprite::create(name);
            sprite->setScale(0.7f);
            auto b = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(PiecePopup::onButton));
            b->setTag(tag);
            m_buttonMenu->addChildAtPosition(b, Anchor::Center, {x, y});
        };
        button("Save Block", 0, -75.f, 45.f);
        button("Save Spike", 1, 75.f, 45.f);
        button("Save Floor", 2, -75.f, 10.f);
        button("Save BG", 3, 75.f, 10.f);
        button("APPLY ALL", 4, 0.f, -30.f);
        button("Clear Deco", 5, -75.f, -65.f);
        button("Reset Pieces", 6, 75.f, -65.f);
        m_status = CCLabelBMFont::create("Select deco, then save.", "bigFont.fnt");
        m_status->setScale(0.35f);
        m_mainLayer->addChildAtPosition(m_status, Anchor::Center, {0.f, -90.f});
        return true;
    }

    void onButton(CCObject* sender) {
        int tag = sender->getTag();
        std::string msg;
        if (tag < 4) msg = savePiece(m_editor, m_ui, static_cast<Slot>(tag));
        else if (tag == 4) msg = applyPieces(m_editor);
        else if (tag == 5) { removeDeco(m_editor); msg = "Deco removed."; }
        else {
            for (int i = 0; i < 4; i++) Mod::get()->setSavedValue<std::string>(slotKey(static_cast<Slot>(i)), "");
            Mod::get()->setSavedValue("piece-colors", matjson::Value::object());
            msg = "All pieces reset.";
        }
        m_status->setString(msg.c_str());
    }

public:
    static PiecePopup* create(LevelEditorLayer* editor, EditorUI* ui) {
        auto p = new PiecePopup;
        if (p->init(editor, ui)) { p->autorelease(); return p; }
        delete p;
        return nullptr;
    }
};
