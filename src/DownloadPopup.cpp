#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include "Updater.hpp"

using namespace geode::prelude;

// Shows what is downloading, with a progress bar and a Cancel button
class DownloadPopup : public geode::Popup {
protected:
    std::string m_id;
    CCLabelBMFont* m_label = nullptr;
    CCLayerColor* m_fill = nullptr;
    int m_shown = -1;

    bool init() {
        if (!Popup::init(260.f, 120.f)) return false;
        m_id = currentDownload();
        this->setTitle("Downloading");
        auto size = m_mainLayer->getContentSize();

        m_label = CCLabelBMFont::create(displayName(m_id).c_str(), "bigFont.fnt");
        m_label->limitLabelWidth(220.f, .5f, .1f);
        m_label->setPosition({ size.width / 2, size.height - 50.f });
        m_mainLayer->addChild(m_label);

        auto track = CCLayerColor::create(ccColor4B{ 0, 0, 0, 160 }, 200.f, 12.f);
        track->setPosition({ size.width / 2 - 100.f, 52.f });
        m_mainLayer->addChild(track);

        m_fill = CCLayerColor::create(ccColor4B{ 90, 230, 110, 255 }, 0.f, 12.f);
        m_fill->setPosition(track->getPosition());
        m_mainLayer->addChild(m_fill);

        auto sprite = ButtonSprite::create("Cancel", "goldFont.fnt", "GJ_button_06.png", .8f);
        auto cancel = CCMenuItemExt::createSpriteExtra(sprite, [](auto) { cancelCurrentDownload(); });
        auto menu = CCMenu::create();
        menu->setPosition({ size.width / 2, 24.f });
        menu->addChild(cancel);
        m_mainLayer->addChild(menu);

        this->schedule(schedule_selector(DownloadPopup::tick), .1f);
        return true;
    }

    void tick(float) {
        // Closes itself when the download finishes or is cancelled
        if (currentDownload() != m_id) return this->onClose(nullptr);

        int percent = downloadPercent();
        if (percent == m_shown) return;
        m_shown = percent;
        m_fill->setContentSize({ 2.f * percent, 12.f });
        m_label->setString((displayName(m_id) + " " + std::to_string(percent) + "%").c_str());
        m_label->limitLabelWidth(220.f, .5f, .1f);
    }

public:
    static DownloadPopup* create() {
        auto ret = new DownloadPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

void openDownloadPopup() {
    if (auto popup = DownloadPopup::create()) popup->show();
}
