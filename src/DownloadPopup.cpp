#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include "Updater.hpp"

using namespace geode::prelude;

// Shows what is downloading, with a progress bar and a Cancel button
class DownloadPopup : public geode::Popup {
protected:
    std::string m_id;
    CCLabelBMFont* m_name = nullptr;
    CCLabelBMFont* m_percent = nullptr;
    CCSprite* m_fill = nullptr;
    float m_barWidth = 0.f;
    float m_barHeight = 0.f;
    int m_shown = -1;

    bool init() {
        if (!Popup::init(280.f, 130.f)) return false;
        m_id = currentDownload();
        this->setTitle("Downloading");
        auto size = m_mainLayer->getContentSize();

        // The only way out is Cancel, so the close button goes
        m_buttonMenu->removeAllChildren();

        m_name = CCLabelBMFont::create(displayName(m_id).c_str(), "bigFont.fnt");
        m_name->limitLabelWidth(230.f, .55f, .1f);
        m_name->setPosition({ size.width / 2, size.height - 52.f });
        m_mainLayer->addChild(m_name);

        // GD's own progress bar: a dark copy underneath, a green copy cut to length on top
        auto track = CCSprite::create("GJ_progressBar_001.png");
        auto fill = CCSprite::create("GJ_progressBar_001.png");
        if (track && fill) {
            float scale = 220.f / track->getContentSize().width;
            m_barWidth = track->getContentSize().width;
            m_barHeight = track->getContentSize().height;
            float left = size.width / 2 - 110.f;

            track->setColor({ 0, 0, 0 });
            track->setOpacity(130);
            track->setScale(scale);
            track->setAnchorPoint({ 0.f, .5f });
            track->setPosition({ left, 62.f });
            m_mainLayer->addChild(track);

            fill->setColor({ 90, 230, 110 });
            fill->setScale(scale);
            fill->setAnchorPoint({ 0.f, .5f });
            fill->setPosition({ left, 62.f });
            fill->setVisible(false);
            m_mainLayer->addChild(fill, 1);
            m_fill = fill;
        }

        m_percent = CCLabelBMFont::create("Starting...", "bigFont.fnt");
        m_percent->setScale(.4f);
        m_percent->setPosition({ size.width / 2, 40.f });
        m_mainLayer->addChild(m_percent);

        auto sprite = ButtonSprite::create("Cancel", "goldFont.fnt", "GJ_button_01.png", .8f);
        auto cancel = CCMenuItemExt::createSpriteExtra(sprite, [](auto) { cancelCurrentDownload(); });
        auto menu = CCMenu::create();
        menu->setPosition({ size.width / 2, 18.f });
        menu->addChild(cancel);
        m_mainLayer->addChild(menu);

        this->schedule(schedule_selector(DownloadPopup::tick), .1f);
        return true;
    }

    // The Back button cancels too
    void keyBackClicked() override { cancelCurrentDownload(); }

    void tick(float) {
        // Closes itself when the download finishes or is cancelled
        if (currentDownload() != m_id) return this->onClose(nullptr);

        int percent = downloadPercent();
        if (percent == m_shown) return;
        m_shown = percent;

        if (m_fill && percent > 0) {
            m_fill->setVisible(true);
            m_fill->setTextureRect(CCRect(0.f, 0.f, m_barWidth * percent / 100.f, m_barHeight));
        }
        m_percent->setString((std::to_string(percent) + "%").c_str());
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
