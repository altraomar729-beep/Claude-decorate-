#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/utils/web.hpp>
#include <matjson.hpp>

using namespace geode::prelude;

static const char* SYSTEM_PROMPT =
    "You are a Geometry Dash level decorator. You receive a JSON array of existing "
    "layout objects (id, x, y, rot, sx, sy) in editor units (30 units = 1 block) and a "
    "style request. Reply with ONLY a JSON array (no prose, no markdown fences) of NEW "
    "decoration objects: {\"id\":int,\"x\":float,\"y\":float,\"rot\":float,\"sx\":float,"
    "\"sy\":float}. Rules: never overlap hitboxes or block the player's path; keep "
    "decoration behind/around the layout (outlines, corner pieces, background silhouettes, "
    "glow, particles-like small objects); use common decoration object IDs (e.g. 1-8 blocks "
    "variants, 40/41 slabs, 140-147 and 467-470 pieces, 1888-1890 chains/outlines); keep "
    "symmetry and rhythm consistent with the layout; stay within the requested object limit.";

class DecoratePopup : public Popup<> {
protected:
    TextInput* m_input = nullptr;
    CCLabelBMFont* m_status = nullptr;
    EventListener<web::WebTask> m_listener;
    bool m_busy = false;

    bool setup() override {
        this->setTitle("Claude Decorator");
        auto size = m_mainLayer->getContentSize();

        m_input = TextInput::create(size.width - 40.f, "Describe the style (e.g. dark neon city)", "chatFont.fnt");
        m_input->setMaxCharCount(200);
        m_input->setPosition(size.width / 2, size.height / 2 + 15.f);
        m_mainLayer->addChild(m_input);

        m_status = CCLabelBMFont::create("Selected objects are used; none selected = whole level.", "chatFont.fnt");
        m_status->setScale(0.5f);
        m_status->setPosition(size.width / 2, size.height / 2 - 20.f);
        m_mainLayer->addChild(m_status);

        auto spr = ButtonSprite::create("Decorate");
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(DecoratePopup::onGo));
        btn->setPosition(size.width / 2, 35.f);
        m_buttonMenu->addChild(btn);
        return true;
    }

    void setStatus(std::string const& s) { m_status->setString(s.c_str()); }

    void onGo(CCObject*) {
        if (m_busy) return;
        auto key = Mod::get()->getSettingValue<std::string>("api-key");
        if (key.empty()) return setStatus("Set your API key in the mod settings first.");

        auto editor = LevelEditorLayer::get();
        if (!editor) return;

        // Collect objects: selection if any, otherwise everything.
        CCArray* src = editor->m_editorUI->getSelectedObjects();
        if (!src || src->count() == 0) src = editor->m_objects;

        int cap = Mod::get()->getSettingValue<int64_t>("max-objects");
        matjson::Value layout = matjson::Value::array();
        int n = 0;
        for (auto obj : CCArrayExt<GameObject*>(src)) {
            if (n++ >= cap) break;
            layout.push(matjson::makeObject({
                {"id", obj->m_objectID},
                {"x", obj->getPositionX()},
                {"y", obj->getPositionY()},
                {"rot", obj->getRotation()},
                {"sx", obj->getScaleX()},
                {"sy", obj->getScaleY()}
            }));
        }

        std::string style = m_input->getString();
        std::string userMsg = fmt::format(
            "Style: {}\nMax new objects: {}\nLayout: {}", style, cap, layout.dump(matjson::NO_INDENTATION));

        auto body = matjson::makeObject({
            {"model", Mod::get()->getSettingValue<std::string>("model")},
            {"max_tokens", 8000},
            {"system", std::string(SYSTEM_PROMPT)},
            {"messages", std::vector<matjson::Value>{
                matjson::makeObject({{"role", "user"}, {"content", userMsg}})
            }}
        });

        web::WebRequest req;
        req.header("x-api-key", key);
        req.header("anthropic-version", "2023-06-01");
        req.header("content-type", "application/json");
        req.bodyJSON(body);
        req.timeout(std::chrono::seconds(120));

        m_busy = true;
        setStatus("Claude is decorating...");
        m_listener.bind([this](web::WebTask::Event* e) {
            if (auto res = e->getValue()) {
                m_busy = false;
                this->handleResponse(res);
            }
        });
        m_listener.setFilter(req.post("https://api.anthropic.com/v1/messages"));
    }

    void handleResponse(web::WebResponse* res) {
        if (!res->ok()) return setStatus(fmt::format("API error {}", res->code()));
        auto json = res->json();
        if (!json) return setStatus("Bad response from API.");

        auto text = (*json)["content"][0]["text"].asString().unwrapOr("");
        // strip accidental code fences
        auto a = text.find('['), b = text.rfind(']');
        if (a == std::string::npos || b == std::string::npos) return setStatus("Claude returned no objects.");
        auto parsed = matjson::parse(text.substr(a, b - a + 1));
        if (!parsed || !parsed->isArray()) return setStatus("Could not parse Claude's reply.");

        auto editor = LevelEditorLayer::get();
        if (!editor) return;

        int placed = 0;
        for (auto const& o : parsed->asArray().unwrap()) {
            int id = o["id"].asInt().unwrapOr(0);
            if (id <= 0) continue;
            float x = o["x"].asDouble().unwrapOr(0);
            float y = o["y"].asDouble().unwrapOr(0);
            auto go = editor->createObject(id, ccp(x, y), true);
            if (!go) continue;
            go->setRotation(o["rot"].asDouble().unwrapOr(0));
            go->updateCustomScaleX(o["sx"].asDouble().unwrapOr(1));
            go->updateCustomScaleY(o["sy"].asDouble().unwrapOr(1));
            placed++;
        }
        setStatus(fmt::format("Placed {} objects. Undo with the editor undo button.", placed));
    }

public:
    static DecoratePopup* create() {
        auto ret = new DecoratePopup();
        if (ret->initAnchored(300.f, 160.f)) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
    void onGoPublic() {}
};

class $modify(ClaudeEditorPause, EditorPauseLayer) {
    bool init(LevelEditorLayer* lel) {
        if (!EditorPauseLayer::init(lel)) return false;
        auto spr = ButtonSprite::create("Claude");
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ClaudeEditorPause::onClaude));
        auto menu = this->getChildByID("guidelines-menu");
        if (!menu) menu = this->getChildByID("settings-menu");
        if (menu) { menu->addChild(btn); menu->updateLayout(); }
        else { btn->setPosition(60.f, 40.f); this->addChild(btn); }
        return true;
    }
    void onClaude(CCObject*) { DecoratePopup::create()->show(); }
};
