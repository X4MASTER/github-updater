#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <map>
#include <set>
#include <sstream>

using namespace geode::prelude;

// Updates found this session: mod id -> download link
static std::map<std::string, std::string> s_updates;

static std::set<std::string> s_prompted;  // versions already asked about
static std::set<std::string> s_installed; // waiting for a restart

static web::WebRequest request() {
    web::WebRequest req;
    req.userAgent("geode-github-updater");
    return req;
}

static void notify(std::string const& text) {
    Notification::create(text, NotificationIcon::Info)->show();
}

static void install(std::string id, std::string url) {
    // Spinner stays on screen until the download finishes
    Ref<Notification> spinner = Notification::create(
        "Downloading " + id + "...", NotificationIcon::Loading, 0.f
    );
    spinner->show();

    async::spawn(request().get(url), [id, spinner](web::WebResponse res) {
        spinner->hide();

        auto mod = Loader::get()->getInstalledMod(id);
        if (!mod || !res.ok()) return notify("Download failed: " + id);

        // Replaces the old .geode file; Geode loads it on next launch
        auto saved = res.into(mod->getPackagePath());
        if (!saved) return notify("Could not save " + id);

        s_updates.erase(id);
        s_installed.insert(id);

        createQuickPopup(
            "Update installed",
            id + " was updated. Restart to use it.",
            "Later", "Restart",
            [](auto, bool yes) {
                if (yes) utils::game::restart(true);
            }
        );
    });
}

static void check(std::string id, std::string repo) {
    if (s_installed.contains(id) || !Loader::get()->getInstalledMod(id)) return;

    auto api = "https://api.github.com/repos/" + repo + "/releases/latest";
    async::spawn(request().get(api), [id](web::WebResponse res) {
        auto mod = Loader::get()->getInstalledMod(id);
        if (!mod || !res.ok()) return log::warn("Check failed for {}", id);

        auto parsed = res.json();
        if (!parsed) return;
        auto json = parsed.unwrap();

        auto tag = json["tag_name"].asString().unwrapOr("");
        auto latest = VersionInfo::parse(tag);
        if (!latest) return log::warn("Bad tag '{}' for {}", tag, id);
        auto version = latest.unwrap();
        if (!(version > mod->getVersion())) return;

        for (auto& asset : json["assets"]) {
            if (asset["name"].asString().unwrapOr("") != id + ".geode") continue;
            auto url = asset["browser_download_url"].asString().unwrapOr("");

            s_updates[id] = url;

            // Never interrupt a level, and only ask once per version
            if (PlayLayer::get() || !s_prompted.insert(id + tag).second) return;

            createQuickPopup(
                "Update available",
                id + " " + tag + " is out. Install it?",
                "Later", "Update",
                [id, url](auto, bool yes) {
                    if (yes) install(id, url);
                }
            );
            return;
        }
        log::warn("No {}.geode in the latest release", id);
    });
}

// Adds an Update button to the mod's page in Geode
$on_mod(Loaded) {
    ModPopupUIEvent().listen([](FLAlertLayer* popup, std::string_view modID, std::optional<Mod*>) {
        std::string id(modID);
        auto found = s_updates.find(id);
        if (found == s_updates.end() || !popup || !popup->m_mainLayer) return;

        // Geode posts this event several times, so only add the button once
        auto menuID = "update-menu"_spr;
        if (popup->m_mainLayer->getChildByID(menuID)) return;

        auto sprite = ButtonSprite::create("Update", "goldFont.fnt", "GJ_button_01.png", .8f);
        if (!sprite) return;
        sprite->setScale(.7f);

        auto url = found->second;
        auto button = CCMenuItemExt::createSpriteExtra(sprite, [id, url](auto sender) {
            sender->setEnabled(false);
            sender->setVisible(false);
            install(id, url);
        });

        auto menu = CCMenu::create();
        menu->setID(menuID);
        auto size = popup->m_mainLayer->getContentSize();
        menu->setPosition({ size.width / 2, size.height });
        menu->addChild(button);
        popup->m_mainLayer->addChild(menu, 100);
    }).leak();
}

static void checkAll() {
    // The updater checks itself; the repo name is filled in at build time
    std::string self = SELF_REPO;
    if (!self.empty()) check(Mod::get()->getID(), self);

    if (Mod::get()->getSettingValue<bool>("level-replays")) {
        check("x4master.level-replays", "X4MASTER/Geode-texture-fix");
    }

    // Format: mod.id=user/repo, other.id=user/repo2
    std::stringstream list(Mod::get()->getSettingValue<std::string>("extra-mods"));
    std::string entry;
    while (std::getline(list, entry, ',')) {
        std::erase(entry, ' ');
        auto eq = entry.find('=');
        if (eq != std::string::npos) {
            check(entry.substr(0, eq), entry.substr(eq + 1));
        }
    }
}

static bool s_started = false;
static float s_elapsed = 0.f;

class $modify(MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        if (!s_started) {
            s_started = true;
            checkAll();
        }
        return true;
    }
};

class $modify(CCScheduler) {
    void update(float dt) {
        CCScheduler::update(dt);
        if (!s_started) return;

        s_elapsed += dt;
        auto minutes = Mod::get()->getSettingValue<int64_t>("check-interval");

        // If the time is up during a level, wait until it is closed
        if (s_elapsed < minutes * 60.f || PlayLayer::get()) return;

        s_elapsed = 0.f;
        checkAll();
    }
};
