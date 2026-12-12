#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/ui/Popup.hpp>
#include <sstream>

using namespace geode::prelude;

static web::WebRequest request() {
    web::WebRequest req;
    req.userAgent("geode-github-updater");
    return req;
}

static void notify(std::string const& text) {
    Notification::create(text, NotificationIcon::Info)->show();
}

static void install(std::string id, std::string url) {
    notify("Downloading " + id + "...");
    async::spawn(request().get(url), [id](web::WebResponse res) {
        auto mod = Loader::get()->getInstalledMod(id);
        if (!mod || !res.ok()) return notify("Download failed: " + id);

        // Replaces the old .geode file; Geode loads it on next launch
        auto saved = res.into(mod->getPackagePath());
        if (!saved) return notify("Could not save " + id);

        notify(id + " updated. Restart GD!");
    });
}

static void check(std::string id, std::string repo) {
    if (!Loader::get()->getInstalledMod(id)) return;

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

class $modify(MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        static bool checked = false;
        if (checked) return true;
        checked = true;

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
        return true;
    }
};
