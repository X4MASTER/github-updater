#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/loader/Dirs.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/MDPopup.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/utils/general.hpp>
#include <algorithm>
#include <functional>
#include <atomic>
#include <deque>
#include <map>
#include <set>
#include <sstream>

#include "Updater.hpp"

using namespace geode::prelude;

struct Update { std::string url, tag, notes; };

static std::map<std::string, Update> s_updates;
static std::set<std::string> s_prompted, s_installed;
static std::deque<std::string> s_queue;
static Ref<Notification> s_spinner;
static std::atomic<int> s_percent = 0;
static std::string s_current;
static int s_pending = 0, s_shown = -1;
static bool s_manual = false, s_needRestart = false;
static std::string s_target; // mod being checked by hand, empty means all
static bool s_started = false;
static float s_elapsed = 0.f;

static Ref<Notification> s_note;
static bool s_checkFailed = false;
static std::map<std::string, std::string> s_names; // id -> name from the repo

static std::map<std::string, Ref<CCTexture2D>> s_logos;

static std::string token() { return Mod::get()->getSettingValue<std::string>("token"); }

static bool listed(char const* setting, std::string const& id) {
    std::stringstream list(Mod::get()->getSettingValue<std::string>(setting));
    std::string entry;
    while (std::getline(list, entry, ',')) {
        std::erase(entry, ' ');
        if (entry == id) return true;
    }
    return false;
}

// Name from the repo's mod.json, then the installed mod, then the id
std::string displayName(std::string const& id) {
    if (s_names.contains(id)) return s_names[id];
    if (auto mod = Loader::get()->getInstalledMod(id)) return std::string(mod->getName());
    return id;
}

static std::deque<std::string> s_log; // recent events for the debug export
static std::map<std::string, std::string> s_changes;
static std::set<std::string> s_downgrade;
static async::TaskHolder<web::WebResponse> s_task;

static Ref<CCMenu> s_pageMenu; // buttons on the open mod page
static std::string s_pageId;
static void refreshPage();

static void logEvent(std::string const& text) {
    s_log.push_back(text);
    if (s_log.size() > 30) s_log.pop_front();
}

// Reuse the notification on screen so they never pile up
static void notify(std::string const& text) {
    logEvent(text);
    if (s_note && s_note->getParent()) return s_note->setString(text);
    s_note = Notification::create(text, NotificationIcon::Info, 1.5f);
    s_note->show();
}

static web::WebRequest request() {
    web::WebRequest req;
    req.userAgent("geode-github-updater");
    if (!token().empty()) req.header("Authorization", "Bearer " + token());
    return req;
}

template <class T>
static float fraction(T value) {
    if constexpr (requires { value.value_or(0.f); }) return value.value_or(0.f);
    else return value;
}

static auto backupPath(std::string const& id) {
    return Mod::get()->getSaveDir() / (id + ".bak");
}

static void downloadNext();

// Returns why it failed, or an empty string on success
static std::string save(std::string const& id, std::string const& tag, web::WebResponse& res) {
    if (!res.ok()) return "download error " + std::to_string(res.code());
    auto const& data = res.data();
    if (data.size() < 4 || data[0] != 'P' || data[1] != 'K') return "not a mod file";

    auto mod = Loader::get()->getInstalledMod(id);
    if (!mod) {
        if (!res.into(dirs::getModsDir() / (id + ".geode"))) return "could not write the file";
        return "";
    }

    // Keep the old file for rollback, and never update without it
    auto old = file::readBinary(mod->getPackagePath());
    if (!old || !file::writeBinary(backupPath(id), old.unwrap())) return "backup failed";
    if (!res.into(mod->getPackagePath())) return "could not write the file";

    Mod::get()->setSavedValue<bool>("backup-" + id, true);
    Mod::get()->setSavedValue<std::string>("from-" + id, tag);
    return "";
}

static void downloadNext() {
    if (!s_current.empty()) return;

    if (s_queue.empty()) {
        if (!s_needRestart) return;
        s_needRestart = false;
        createQuickPopup("Done", "Restart to use your updates.", "Later", "Restart",
            [](auto, bool yes) { if (yes) utils::game::restart(true); });
        return;
    }

    s_current = s_queue.front();
    s_queue.pop_front();
    auto id = s_current;
    auto update = s_updates[id];

    s_percent = 0;
    s_shown = -1;
    s_spinner = Notification::create("Downloading " + displayName(id), NotificationIcon::Loading, 0.f);
    s_spinner->show();
    refreshPage();

    auto req = request();
    if (update.url.find("api.github.com") != std::string::npos) {
        req.header("Accept", "application/octet-stream");
    }
    req.onProgress([](web::WebProgress const& p) {
        // Runs off the main thread, so only store the number
        s_percent = static_cast<int>(fraction(p.downloadProgress()));
    });

    s_task.spawn(req.get(update.url), [id, tag = update.tag](web::WebResponse res) {
        s_spinner->hide();
        s_spinner = nullptr;
        s_current.clear();
        refreshPage();

        auto error = save(id, tag, res);
        logEvent(id + " " + tag + ": " + (error.empty() ? "installed" : error));
        if (error.empty()) {
            s_installed.insert(id);
            s_updates.erase(id);
            s_needRestart = true;
            auto history = "- " + displayName(id) + " " + tag + "\n" +
                Mod::get()->getSavedValue<std::string>("history");
            Mod::get()->setSavedValue<std::string>("history", history.substr(0, 2000));
        } else {
            FLAlertLayer::create(
                "Update failed", (displayName(id) + ": " + error).c_str(), "OK"
            )->show();
        }
        downloadNext();
    });
}

static void install(std::string const& id) {
    if (!s_updates.contains(id) || s_current == id) return;
    if (std::find(s_queue.begin(), s_queue.end(), id) != s_queue.end()) return;
    s_queue.push_back(id);
    downloadNext();
}

static void cancelDownload() {
    if (s_current.empty()) return;
    refreshPage();
    s_task.cancel();
    if (s_spinner) s_spinner->hide();
    s_spinner = nullptr;
    s_current.clear();
    s_queue.clear();
    notify("Download cancelled");
    downloadNext();
}

static void skip(std::string const& id) {
    Mod::get()->setSavedValue<std::string>("skip-" + id, s_updates[id].tag);
    s_updates.erase(id);
    (void)Mod::get()->saveData(); // keep it even if GD is closed by force
    refreshPage();
    notify("Skipped this version");
}

static void rollback(std::string const& id) {
    auto mod = Loader::get()->getInstalledMod(id);
    auto old = file::readBinary(backupPath(id));
    if (!mod || !old || !file::writeBinary(mod->getPackagePath(), old.unwrap())) {
        return notify("Rollback failed");
    }
    // Don't offer the version you just rolled back from
    auto from = Mod::get()->getSavedValue<std::string>("from-" + id);
    Mod::get()->setSavedValue<std::string>("skip-" + id, from);
    Mod::get()->setSavedValue<bool>("backup-" + id, false);
    s_installed.insert(id);
    (void)Mod::get()->saveData();
    refreshPage();
    notify("Old version restored. Restart GD.");
}

// Shows one popup for everything the last check found
static void present() {
    refreshPage();
    if (PlayLayer::get()) return;

    if (s_manual) {
        for (auto const& [id, update] : s_updates) {
            if (!s_target.empty() && id != s_target) continue;
            s_prompted.insert(id + "|" + update.tag);
            auto what = s_downgrade.contains(id) ? "Older version found: " : "Update found: ";
            notify(what + displayName(id) + " " + update.tag);
        }
        bool none = s_target.empty() ? s_updates.empty() : !s_updates.contains(s_target);
        if (none && !s_checkFailed) notify("No new updates found");
        return;
    }

    std::vector<std::string> fresh;
    for (auto const& [id, update] : s_updates) {
        if (!s_prompted.insert(id + "|" + update.tag).second) continue;
        if (listed("auto-update", id) && !s_downgrade.contains(id)) install(id);
        else fresh.push_back(id);
    }

    if (fresh.empty()) {
        if (!s_current.empty()) return;
        return;
    }

    std::string text;
    for (auto const& id : fresh) {
        auto const& update = s_updates[id];
        if (fresh.size() > 1) text += "# " + displayName(id) + "\n";
        text += "**" + update.tag + "**\n\n" + update.notes + "\n\n";
        if (s_changes.contains(id)) text += "# Changes since yours\n" + s_changes[id] + "\n\n";
    }

    auto title = fresh.size() == 1 ? displayName(fresh[0]) : std::string("Updates available");
    auto popup = MDPopup::create(
        title.c_str(), text,
        "Later", fresh.size() == 1 ? "Update" : "Update all",
        [fresh](bool yes) {
            if (yes) for (auto const& id : fresh) install(id);
        }
    );

    popup->show();

    // Logos sit just left of the title, using the title's real position
    auto logoArea = popup->m_mainLayer->getContentSize();
    float logoX = 30.f;
    float logoY = logoArea.height - 26.f;
    for (auto child : popup->m_mainLayer->getChildrenExt()) {
        auto titleLabel = typeinfo_cast<CCLabelBMFont*>(child);
        if (titleLabel && std::string(titleLabel->getString()) == title) {
            logoX = titleLabel->boundingBox().getMinX() - 18.f;
            logoY = titleLabel->getPositionY();
        }
    }
    int logosShown = 0;
    for (auto const& id : fresh) {
        if (!s_logos.contains(id) || logosShown == 2) continue;
        auto logo = CCSprite::createWithTexture(s_logos[id]);
        logo->setScale(24.f / std::max(1.f, logo->getContentSize().width));
        logo->setPosition({ logoX, logoY });
        popup->m_mainLayer->addChild(logo, 20);
        logoX -= 28.f;
        ++logosShown;
    }
}

using Done = std::function<void(web::WebResponse&)>;

// Looks for a repo file at the root, then in mod/
static void fetchFile(std::string repo, std::string ref, std::string file, Done done, bool sub = false) {
    auto url = "https://raw.githubusercontent.com/" + repo + "/" + ref + (sub ? "/mod/" : "/") + file;
    async::spawn(request().get(url), [=](web::WebResponse res) {
        if (!res.ok() && !sub) return fetchFile(repo, ref, file, done, true);
        done(res);
    });
}

// Returns why this release can't run here, or an empty string
static std::string incompatible(matjson::Value& data) {
#ifdef GEODE_IS_WINDOWS
    char const* platform = "win";
#else
    char const* platform = "android";
#endif
    auto gd = data["gd"].asString().unwrapOr("");
    if (gd.empty()) gd = data["gd"][platform].asString().unwrapOr("");
    if (gd != "*" && gd != GEODE_GD_VERSION_STRING) return "does not support your GD version";

    auto needed = VersionInfo::parse(data["geode"].asString().unwrapOr(""));
    if (needed && needed.unwrap() > Loader::get()->getVersion()) return "needs a newer Geode";
    return "";
}

static void fetchInfo(std::string id, std::string repo, std::string tag) {
    ++s_pending;
    fetchFile(repo, tag, "mod.json", [id](web::WebResponse& res) {
        auto json = res.json();
        if (res.ok() && json) {
            auto data = json.unwrap();
            auto name = data["name"].asString().unwrapOr("");
            if (!name.empty()) s_names[id] = name;

            auto problem = incompatible(data);
            if (!problem.empty()) {
                if (s_manual) notify(displayName(id) + " " + problem);
                s_updates.erase(id);
            } else {
                for (auto& dep : data["dependencies"]) {
                    auto key = std::string(dep.getKey().value_or(""));
                    if (key.empty() || !dep["required"].asBool().unwrapOr(true)) continue;
                    if (!Loader::get()->getInstalledMod(key) && s_updates.contains(id)) {
                        s_updates[id].notes += "\n\n**Missing dependency:** " + key;
                    }
                }
            }
        }
        if (--s_pending == 0) present();
    });

    s_changes.erase(id);
    auto mod = Loader::get()->getInstalledMod(id);
    if (mod && !s_downgrade.contains(id)) {
        auto have = mod->getVersion().toNonVString();
        ++s_pending;
        fetchFile(repo, tag, "changelog.md", [id, have](web::WebResponse& res) {
            if (res.ok()) {
                auto text = res.string().unwrapOr("");
                auto end = text.find("## v" + have);
                if (end == std::string::npos) end = text.find("## " + have);
                auto start = text.find("## ");
                if (end != std::string::npos && start < end) {
                    s_changes[id] = text.substr(start, std::min<size_t>(end - start, 4000));
                }
            }
            if (--s_pending == 0) present();
        });
    }

    ++s_pending;
    fetchFile(repo, tag, "logo.png", [id](web::WebResponse& res) {
        if (res.ok()) {
            auto const& data = res.data();
            auto image = new CCImage();
            if (image->initWithImageData(const_cast<uint8_t*>(data.data()), data.size())) {
                auto texture = new CCTexture2D();
                if (texture->initWithImage(image)) s_logos[id] = texture;
                texture->release();
            }
            image->release();
        }
        if (--s_pending == 0) present();
    });
}

// Adds the repo behind a copied GitHub link
static void addFromClipboard() {
    auto link = std::string(utils::clipboard::read());
    auto at = link.find("github.com/");
    if (at == std::string::npos) return notify("Copy a GitHub link first");

    std::stringstream path(link.substr(at + 11));
    std::string owner, name;
    std::getline(path, owner, '/');
    std::getline(path, name, '/');
    name = name.substr(0, name.find_first_of("?# \n"));
    if (name.ends_with(".git")) name.erase(name.size() - 4);
    if (owner.empty() || name.empty()) return notify("That link has no repo");

    auto repo = owner + "/" + name;
    fetchFile(repo, "HEAD", "mod.json", [repo](web::WebResponse& res) {
        auto json = res.json();
        if (!res.ok() || !json) return notify("No mod.json found in " + repo);
        auto id = json.unwrap()["id"].asString().unwrapOr("");
        if (id.empty() || id.find_first_of(",= ") != std::string::npos) return notify("Bad mod ID");

        createQuickPopup(
            "Add mod?", id + " from " + repo + ". Only add repos you trust.",
            "Cancel", "Add",
            [id, repo](auto, bool yes) {
                if (!yes) return;
                auto list = Mod::get()->getSettingValue<std::string>("repos");
                if (!list.empty()) list += ", ";
                Mod::get()->setSettingValue<std::string>("repos", list + "https://github.com/" + repo);
                notify("Added " + id);
            }
        );
    });
}

// "v1.2.0-build.7" or "v1.2.0+build7" becomes "v1.2.0"
static std::string versionPart(std::string tag) {
    auto build = tag.find("build");
    if (build != std::string::npos) tag.erase(build);
    while (!tag.empty() && std::string("-+._ ").find(tag.back()) != std::string::npos) {
        tag.pop_back();
    }
    return tag;
}

static void handle(std::string const& id, std::string const& repo, bool beta, web::WebResponse& res) {
    if (!res.ok()) {
        s_checkFailed = true;
        if (s_manual) notify("Could not check " + displayName(id) + " (error " + std::to_string(res.code()) + ")");
        logEvent(id + ": check failed " + std::to_string(res.code()));
        return log::warn("Check failed for {}", id);
    }
    auto parsed = res.json();
    if (!parsed) return;
    auto json = parsed.unwrap();

    // The beta list is newest first and includes pre-releases
    if (beta) {
        bool found = false;
        for (auto& release : json) {
            auto first = release;
            json = first;
            found = true;
            break;
        }
        if (!found) return;
    }

    auto tag = json["tag_name"].asString().unwrapOr("");
    auto latest = VersionInfo::parse(versionPart(tag));
    if (!latest) return log::warn("Bad tag '{}' for {}", tag, id);
    auto version = latest.unwrap();
    auto mod = Loader::get()->getInstalledMod(id);
    s_downgrade.erase(id);
    bool older = false;
    if (mod && !(version > mod->getVersion())) {
        // Only offer an older release when you check that mod by hand
        older = mod->getVersion() > version && s_manual && s_target == id;
        if (!older) return;
    }
    if (Mod::get()->getSavedValue<std::string>("skip-" + id) == tag) return;

    auto notes = json["body"].asString().unwrapOr("");
    for (auto& asset : json["assets"]) {
        if (asset["name"].asString().unwrapOr("") != id + ".geode") continue;
        auto url = asset[token().empty() ? "browser_download_url" : "url"].asString().unwrapOr("");
        if (older) {
            s_downgrade.insert(id);
            notes = "**Warning: this is older than your installed version.**\n\n" + notes;
        }
        s_updates[id] = { url, tag, notes };
        fetchInfo(id, repo, tag);
        return;
    }
}

static void check(std::string id, std::string repo) {
    if (s_installed.contains(id) || Mod::get()->getSavedValue<bool>("off-" + id)) return;
    bool installed = Loader::get()->getInstalledMod(id) != nullptr;
    bool disabled = installed && !Loader::get()->getLoadedMod(id);
    if (disabled && !Mod::get()->getSettingValue<bool>("check-disabled")) return;
    if (!installed && !Mod::get()->getSettingValue<bool>("install-missing")) return;

    bool beta = Mod::get()->getSettingValue<bool>("beta");
    auto api = "https://api.github.com/repos/" + repo +
        (beta ? "/releases?per_page=1" : "/releases/latest");

    ++s_pending;
    async::spawn(request().get(api), [id, repo, beta](web::WebResponse res) {
        handle(id, repo, beta, res);
        if (--s_pending == 0) present();
    });
}

// Every mod the updater looks after, with its repo
static void checkAll(bool manual);
static std::set<std::string> s_resolving;

// Turns the pasted links into "owner/repo"
static std::vector<std::string> linkedRepos() {
    std::vector<std::string> out;
    auto text = Mod::get()->getSettingValue<std::string>("repos");
    std::replace(text.begin(), text.end(), ',', ' ');
    std::stringstream words(text);
    std::string link;
    while (words >> link) {
        auto at = link.find("github.com/");
        if (at == std::string::npos) continue;
        std::stringstream path(link.substr(at + 11));
        std::string owner, name;
        std::getline(path, owner, '/');
        std::getline(path, name, '/');
        name = name.substr(0, name.find_first_of("?#"));
        if (name.ends_with(".git")) name.erase(name.size() - 4);
        if (!owner.empty() && !name.empty()) out.push_back(owner + "/" + name);
    }
    return out;
}

static void writeLinks(std::vector<std::string> const& repos) {
    std::string out;
    for (auto const& repo : repos) {
        out += (out.empty() ? "" : ", ") + ("https://github.com/" + repo);
    }
    Mod::get()->setSettingValue<std::string>("repos", out);
}

bool isLinked(std::string const& id) {
    for (auto const& repo : linkedRepos()) {
        if (Mod::get()->getSavedValue<std::string>("repo-id-" + repo) == id) return true;
    }
    return false;
}

void removeLinked(std::string const& id) {
    std::vector<std::string> keep;
    for (auto const& repo : linkedRepos()) {
        if (Mod::get()->getSavedValue<std::string>("repo-id-" + repo) != id) keep.push_back(repo);
    }
    writeLinks(keep);
}

// Reads each new link's mod.json to learn the mod ID. Links that aren't Geode mods are removed
static void resolveRepos() {
    for (auto const& repo : linkedRepos()) {
        if (!Mod::get()->getSavedValue<std::string>("repo-id-" + repo).empty()) continue;
        if (!s_resolving.insert(repo).second) continue;

        fetchFile(repo, "HEAD", "mod.json", [repo](web::WebResponse& res) {
            s_resolving.erase(repo);
            std::string id, name;
            if (auto json = res.json(); res.ok() && json) {
                auto data = json.unwrap();
                id = data["id"].asString().unwrapOr("");
                name = data["name"].asString().unwrapOr(id);
                if (!data.contains("geode")) id.clear();
            }

            if (id.empty()) {
                auto rest = linkedRepos();
                std::erase(rest, repo);
                writeLinks(rest);
                FLAlertLayer::create(
                    "Not a Geode mod",
                    (repo + " has no mod.json, so it was not added.").c_str(), "OK"
                )->show();
                return;
            }

            Mod::get()->setSavedValue<std::string>("repo-id-" + repo, id);
            (void)Mod::get()->saveData();
            s_names[id] = name;
            notify("Added " + name);
            checkAll(false);
        });
    }
}

std::map<std::string, std::string> targets() {
    std::map<std::string, std::string> list;

    std::string self = SELF_REPO;
    if (!self.empty()) list[Mod::get()->getID()] = self;

    if (Mod::get()->getSettingValue<bool>("level-replays")) {
        list["x4master.level-replays"] = "X4MASTER/Geode-texture-fix";
    }

    for (auto const& repo : linkedRepos()) {
        auto id = Mod::get()->getSavedValue<std::string>("repo-id-" + repo);
        if (!id.empty()) list[id] = repo;
    }

    std::stringstream extra(Mod::get()->getSettingValue<std::string>("extra-mods"));
    std::string entry;
    while (std::getline(extra, entry, ',')) {
        std::erase(entry, ' ');
        auto eq = entry.find('=');
        if (eq != std::string::npos) list[entry.substr(0, eq)] = entry.substr(eq + 1);
    }
    return list;
}

static bool busy() {
    return s_pending > 0 || !s_current.empty() || !s_queue.empty();
}

// One place that decides what state a mod is in
std::string statusOf(std::string const& id) {
    if (Mod::get()->getSavedValue<bool>("off-" + id)) return "Turned off";
    if (s_current == id) return "Downloading";
    if (s_installed.contains(id)) return "Restart needed";
    if (s_updates.contains(id)) return "Update: " + s_updates[id].tag;
    auto mod = Loader::get()->getInstalledMod(id);
    if (!mod) return "Not installed";
    return "Installed " + mod->getVersion().toVString();
}

static void checkAll(bool manual = false) {
    if (busy() || (!manual && Mod::get()->getSettingValue<bool>("pause"))) return;
    s_manual = manual;
    s_checkFailed = false;
    s_target.clear();
    s_updates.clear();
    for (auto const& [id, repo] : targets()) check(id, repo);
}

void checkOne(std::string const& id) {
    if (busy()) return;
    if (s_installed.contains(id)) return notify("Restart GD first");

    auto list = targets();
    if (!list.contains(id)) return;

    s_manual = true;
    s_checkFailed = false;
    s_target = id;
    s_updates.erase(id);
    std::erase_if(s_prompted, [&](std::string const& key) { return key.starts_with(id + "|"); });
    refreshPage();
    notify("Checking " + displayName(id));
    check(id, list[id]);
}

// Same dark round style as the settings gear on the popup
template <class F>
static void addButton(CCMenu* menu, char const* frame, F action) {
    auto sprite = CircleButtonSprite::createWithSprite(
        frame, 1.f, CircleBaseColor::DarkPurple, CircleBaseSize::Medium
    );
    if (!sprite) return;
    sprite->setScale(32.f / sprite->getContentSize().width);
    auto button = CCMenuItemExt::createSpriteExtra(sprite, [action](auto) { action(); });
    menu->addChild(button);
}

// Copies a report to the clipboard. The token is never included
static void exportLog() {
    std::string out = "GitHub Updater " + Mod::get()->getVersion().toVString() +
        "\nGeode " + Loader::get()->getVersion().toVString() +
        "\nGD " + GEODE_GD_VERSION_STRING + "\n\nMods:\n";
    for (auto const& [id, repo] : targets()) {
        auto mod = Loader::get()->getInstalledMod(id);
        out += id + " = " + repo + " " + (mod ? mod->getVersion().toVString() : "not installed") + "\n";
    }
    out += "\nEvents:\n";
    for (auto const& line : s_log) out += line + "\n";
    utils::clipboard::write(out);
    notify("Debug log copied");
}

static void fillPage(CCMenu* menu, std::string const& id) {
    if (targets().contains(id)) {
        addButton(menu, "check.png"_spr, [id] { checkOne(id); });
    }
    if (!s_current.empty() && (id == s_current || id == Mod::get()->getID())) {
        addButton(menu, "cancel.png"_spr, [] { cancelDownload(); });
    }
    if (id == Mod::get()->getID()) {
        addButton(menu, "list.png"_spr, [] { openModList(); });
        addButton(menu, "add.png"_spr, [] { addFromClipboard(); });
        addButton(menu, "history.png"_spr, [] {
            auto log = Mod::get()->getSavedValue<std::string>("history");
            if (log.empty()) log = "Nothing updated yet.";
            MDPopup::create("Update history", log, "OK")->show();
        });
    }
    if (s_updates.contains(id)) {
        addButton(menu, "update.png"_spr, [id] { install(id); });
        addButton(menu, "skip.png"_spr, [id] { if (s_updates.contains(id)) skip(id); });
    }
    if (Mod::get()->getSavedValue<bool>("backup-" + id)) {
        addButton(menu, "rollback.png"_spr, [id] { rollback(id); });
    }
    if (!Mod::get()->getSavedValue<std::string>("skip-" + id).empty()) {
        addButton(menu, "unskip.png"_spr, [id] {
            Mod::get()->setSavedValue<std::string>("skip-" + id, "");
            (void)Mod::get()->saveData();
            checkOne(id);
        });
    }
}

// Redraws the buttons without leaving the page
static void refreshPage() {
    // Queued: a button must not be removed while its own tap is running
    queueInMainThread([] {
        if (!s_pageMenu || !s_pageMenu->getParent()) return;
        s_pageMenu->removeAllChildren();
        fillPage(s_pageMenu, s_pageId);
        s_pageMenu->updateLayout();
    });
}

void installUpdate(std::string const& id) {
    install(id);
}

$on_mod(Loaded) {
    listenForSettingChanges<std::string>("repos", [](std::string) { resolveRepos(); });
    resolveRepos();


    ModPopupUIEvent().listen([](FLAlertLayer* popup, std::string_view modID, std::optional<Mod*>) {
        std::string id(modID);
        if (!popup || !popup->m_mainLayer) return;
        auto menuID = "update-menu"_spr;
        if (popup->m_mainLayer->getChildByID(menuID)) return;

        auto menu = CCMenu::create();
        menu->setID(menuID);

        s_pageMenu = menu;
        s_pageId = id;
        fillPage(menu, id);

        // A column just outside the right edge, clear of the description
        auto size = popup->m_mainLayer->getContentSize();
        menu->ignoreAnchorPointForPosition(false);
        menu->setAnchorPoint({ .5f, 0.f });
        menu->setContentSize({ 36.f, 230.f });
        menu->setPosition({ size.width + 26.f, 0.f });
        menu->setLayout(ColumnLayout::create()->setGap(6.f)->setAxisAlignment(AxisAlignment::Start));
        menu->updateLayout();
        popup->m_mainLayer->addChild(menu, 100);
    }).leak();
}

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

        if (s_spinner && s_shown != s_percent) {
            s_shown = s_percent;
            s_spinner->setString("Downloading " + displayName(s_current) + " " + std::to_string(s_shown) + "%");
        }

        s_elapsed += dt;
        auto minutes = Mod::get()->getSettingValue<int64_t>("check-interval");
        if (s_elapsed < minutes * 60.f || PlayLayer::get()) return;
        s_elapsed = 0.f;
        checkAll();
    }
};

void copyDebugLog() { exportLog(); }
