#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <sstream>
#include "Updater.hpp"

using namespace geode::prelude;

// Removes a mod you added from the "extra-mods" setting
static void removeExtra(std::string const& id) {
    removeLinked(id);
    std::stringstream list(Mod::get()->getSettingValue<std::string>("extra-mods"));
    std::string entry, kept;
    while (std::getline(list, entry, ',')) {
        std::erase(entry, ' ');
        if (entry.empty() || entry.starts_with(id + "=")) continue;
        kept += (kept.empty() ? "" : ", ") + entry;
    }
    Mod::get()->setSettingValue<std::string>("extra-mods", kept);
}

class ModList : public geode::Popup {
protected:
    ScrollLayer* m_list = nullptr;

    bool init() {
        if (!Popup::init(380.f, 260.f)) return false;
        this->setTitle("My mods");

        m_list = ScrollLayer::create({ 350.f, 200.f });
        m_list->ignoreAnchorPointForPosition(false);
        m_list->setAnchorPoint({ .5f, .5f });
        m_list->setPosition({ 190.f, 115.f });
        m_mainLayer->addChild(m_list);
        this->fill();

        // Keeps the status text current while checks run
        this->schedule(schedule_selector(ModList::refresh), .5f);
        return true;
    }

    std::string m_state;

    std::string snapshot() {
        std::string out;
        for (auto const& [id, repo] : targets()) out += id + statusOf(id) + ";";
        return out;
    }

    void refresh(float) {
        if (snapshot() != m_state) this->fill();
    }

    void fill() {
        m_state = snapshot();
        auto content = m_list->m_contentLayer;
        content->removeAllChildren();

        auto list = targets();
        float rowHeight = 40.f;
        float height = std::max(200.f, list.size() * rowHeight);
        content->setContentSize({ 350.f, height });

        float y = height - rowHeight / 2;
        for (auto const& [id, repo] : list) {
            auto name = CCLabelBMFont::create(displayName(id).c_str(), "bigFont.fnt");
            name->setAnchorPoint({ 0.f, .5f });
            name->limitLabelWidth(200.f, .5f, .1f);
            name->setPosition({ 8.f, y + 7.f });
            content->addChild(name);

            auto status = CCLabelBMFont::create(statusOf(id).c_str(), "chatFont.fnt");
            status->setAnchorPoint({ 0.f, .5f });
            status->limitLabelWidth(200.f, .6f, .1f);
            status->setPosition({ 8.f, y - 10.f });
            content->addChild(status);

            auto menu = CCMenu::create();
            menu->setPosition({ 0.f, 0.f });
            content->addChild(menu);

            bool on = !Mod::get()->getSavedValue<bool>("off-" + id);
            auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.6f, [id](auto) {
                bool off = Mod::get()->getSavedValue<bool>("off-" + id);
                Mod::get()->setSavedValue<bool>("off-" + id, !off);
                (void)Mod::get()->saveData();
            });
            toggle->toggle(on);
            toggle->setPosition({ 330.f, y });
            menu->addChild(toggle);

            auto check = CircleButtonSprite::createWithSprite(
                "check.png"_spr, 1.f, CircleBaseColor::DarkPurple, CircleBaseSize::Medium
            );
            check->setScale(.65f);
            auto checkButton = CCMenuItemExt::createSpriteExtra(check, [id](auto) { checkOne(id); });
            checkButton->setPosition({ 292.f, y });
            menu->addChild(checkButton);

            if (statusOf(id).starts_with("Update:")) {
                auto icon = CircleButtonSprite::createWithSprite(
                    "update.png"_spr, 1.f, CircleBaseColor::DarkPurple, CircleBaseSize::Medium
                );
                icon->setScale(.65f);
                auto update = CCMenuItemExt::createSpriteExtra(icon, [id](auto) { installUpdate(id); });
                update->setPosition({ 216.f, y });
                menu->addChild(update);
            }

            // Built-in entries have their own setting, only added mods can be removed
            auto extra = Mod::get()->getSettingValue<std::string>("extra-mods");
            if (isLinked(id) || extra.find(id + "=") != std::string::npos) {
                auto sprite = CCSprite::createWithSpriteFrameName("GJ_deleteBtn_001.png");
                sprite->setScale(.55f);
                auto remove = CCMenuItemExt::createSpriteExtra(sprite, [this, id](auto) {
                    createQuickPopup("Remove mod?", "Stop updating " + id + "?", "Cancel", "Remove",
                        [self = Ref(this), id](auto, bool yes) {
                            if (!yes) return;
                            removeExtra(id);
                            self->fill();
                        });
                });
                remove->setPosition({ 254.f, y });
                menu->addChild(remove);
            }
            y -= rowHeight;
        }
        m_list->moveToTop();
    }

public:
    static ModList* create() {
        auto ret = new ModList();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

void openModList() {
    ModList::create()->show();
}
