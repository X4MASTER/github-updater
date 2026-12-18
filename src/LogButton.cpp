#include <Geode/Geode.hpp>
#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/loader/Mod.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>

using namespace geode::prelude;

void copyDebugLog(); // in main.cpp

// A setting that is only a button, no saved value
class CopyLogSettingV3 : public SettingV3 {
public:
    static Result<std::shared_ptr<SettingV3>> parse(
        std::string const& key, std::string const& modID, matjson::Value const& json
    ) {
        auto res = std::make_shared<CopyLogSettingV3>();
        auto root = checkJson(json, "CopyLogSettingV3");
        res->init(key, modID, root);
        res->parseNameAndDescription(root);
        res->parseEnableIf(root);
        root.checkUnknownKeys();
        return root.ok(std::static_pointer_cast<SettingV3>(res));
    }

    bool load(matjson::Value const&) override { return true; }
    bool save(matjson::Value&) const override { return true; }
    bool isDefaultValue() const override { return true; }
    void reset() override {}

    SettingNodeV3* createNode(float width) override;
};

class CopyLogNodeV3 : public SettingNodeV3 {
protected:
    bool init(std::shared_ptr<CopyLogSettingV3> setting, float width) {
        if (!SettingNodeV3::init(setting, width)) return false;

        auto sprite = ButtonSprite::create("Copy", "goldFont.fnt", "GJ_button_01.png", .8f);
        sprite->setScale(.5f);
        auto button = CCMenuItemExt::createSpriteExtra(sprite, [](auto) { copyDebugLog(); });
        this->getButtonMenu()->addChildAtPosition(button, Anchor::Center);
        this->getButtonMenu()->setContentWidth(60);
        this->getButtonMenu()->updateLayout();
        this->updateState(nullptr);
        return true;
    }

    void onButton(CCObject*) { copyDebugLog(); }

    void onCommit() override {}
    void onResetToDefault() override {}

public:
    static CopyLogNodeV3* create(std::shared_ptr<CopyLogSettingV3> setting, float width) {
        auto ret = new CopyLogNodeV3();
        if (ret->init(setting, width)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool hasUncommittedChanges() const override { return false; }
    bool hasNonDefaultValue() const override { return false; }
};

SettingNodeV3* CopyLogSettingV3::createNode(float width) {
    return CopyLogNodeV3::create(
        std::static_pointer_cast<CopyLogSettingV3>(shared_from_this()), width
    );
}

$on_mod(Loaded) {
    (void)Mod::get()->registerCustomSettingType("copy-log", &CopyLogSettingV3::parse);
}
