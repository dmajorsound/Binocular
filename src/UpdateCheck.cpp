// =====================================================================================================================
//  Binocular - UpdateCheck.cpp
//
//  The update check and the installer download (see UpdateCheck.h). Two background threads at most: one for the
//  check, one for a download. They are joined when the plug-in is unloaded.
// =====================================================================================================================

#include "UpdateCheck.h"
#include "ErrorLog.h"

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

#ifndef JucePlugin_VersionString
#define JucePlugin_VersionString "0.0.0"  // the self-test program
#endif

namespace bn {

// Where the newest release (betas included) comes from, in this order. All three answer in the shape of GitHub's API
// ("tag_name", "html_url", "assets"). GitHub's API allows only 60 requests an hour per internet connection (a whole
// school shares one), so it is the last resort: the first two are plain files that have no such limit.
static const char* kSources[] = {
    "https://dmajorsound.com/software/dl.php?t=binocular&info=release",
    "https://raw.githubusercontent.com/dmajorsound/Collector/versions/releases/Binocular.json",
    "https://api.github.com/repos/dmajorsound/Binocular/releases?per_page=1",
};
static const char* kAssetBase = "https://github.com/dmajorsound/Binocular/releases/download/";

// ---- state of the check
static std::atomic<bool> g_started{false};  // the check ran (once per host session)
static std::atomic<int> g_newer{0};         // the newer version as a number, 0: none
static std::mutex g_mu;
static std::string g_url, g_asset;

// download state (guarded by g_mu)
static DownloadState g_dl = DownloadState::idle;
static DownloadError g_dlErr = DownloadError::none;
static double g_prog = 0;
static std::string g_path, g_err, g_folder;
static bool g_installAfter = false, g_installDone = false;
static std::atomic<bool> g_quit{false};

// the background threads; joined when the plug-in is unloaded, so they never run on in an unloaded module
static struct Worker {
    std::thread check, download;

    ~Worker() {
        g_quit = true;
        if (check.joinable())
            check.join();
        if (download.joinable())
            download.join();
    }
} g_worker;

// ---------------------------------------------------------------------------------------------------------------------
//  Reading GitHub's answer (a small JSON reader: only the few string fields we need)
// ---------------------------------------------------------------------------------------------------------------------

// the first "key": "value" in the JSON text, starting at `from` (*next: just after it)
static std::string jsonString(const std::string& js, const char* key, size_t from = 0, size_t* next = nullptr) {
    const std::string k = std::string("\"") + key + "\"";
    size_t p = js.find(k, from);
    if (p == std::string::npos)
        return {};
    p = js.find(':', p + k.size());
    if (p == std::string::npos)
        return {};
    p = js.find('"', p);
    if (p == std::string::npos)
        return {};
    const size_t e = js.find('"', p + 1);
    if (e == std::string::npos || e - p > 400)
        return {};
    if (next)
        *next = e + 1;
    return js.substr(p + 1, e - p - 1);
}

// "v1.0.4", "1.0.4-beta" -> 10004
static int versionCode(const std::string& v) {
    std::vector<int> r;
    int cur = -1;
    for (char ch : v) {
        if (ch >= '0' && ch <= '9')
            cur = (cur < 0 ? 0 : cur * 10) + (ch - '0');
        else if (cur >= 0) {
            r.push_back(cur);
            cur = -1;
            if (ch != '.')
                break;  // stop at a suffix
        }
    }
    if (cur >= 0)
        r.push_back(cur);
    while (r.size() < 3)
        r.push_back(0);
    if (r[0] > 99 || r[1] > 99 || r[2] > 99)
        return 0;
    return r[0] * 10000 + r[1] * 100 + r[2];
}

[[maybe_unused]] static bool endsWith(const std::string& s, const char* e) {
    const size_t n = strlen(e);
    return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}

// the installer for this system among the release's files: Mac "...-mac.dmg", Windows "...-win64.exe", never an
// uninstaller
static std::string pickAsset(const std::string& js) {
    size_t at = 0;
    for (;;) {
        size_t next = 0;
        const std::string u = jsonString(js, "browser_download_url", at, &next);
        if (u.empty())
            return {};
        at = next;
        if (u.compare(0, strlen(kAssetBase), kAssetBase) != 0 || u.find("uninstall") != std::string::npos)
            continue;
#if JUCE_MAC
        if (endsWith(u, "-mac.dmg"))
            return u;
#elif JUCE_WINDOWS
        if (endsWith(u, "-win64.exe"))
            return u;
#endif
    }
}

// ---------------------------------------------------------------------------------------------------------------------
//  The check
// ---------------------------------------------------------------------------------------------------------------------

// Asks for the newest release (4 s timeout per source, see kSources). Only a release on github.com that is newer than
// this build counts.
void updateCheckStart() {
    if (g_started.exchange(true))
        return;  // once per host session
    g_worker.check = std::thread([] {
        std::string js;
        for (const char* source : kSources) {
            if (g_quit)
                return;
            juce::URL url(source);
            int status = 0;
            std::unique_ptr<juce::InputStream> in = url.createInputStream(
                juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                    .withExtraHeaders(
                        "Accept: application/vnd.github+json\r\nUser-Agent: Binocular/" JucePlugin_VersionString)
                    .withConnectionTimeoutMs(4000)
                    .withStatusCode(&status));
            if (in == nullptr || status != 200)
                continue;  // this source doesn't answer: the next one
            js = in->readEntireStreamAsString().substring(0, 2000000).toStdString();
            if (js.find("\"tag_name\"") != std::string::npos)
                break;  // a release: done
            js.clear();
        }
        if (js.empty())
            return;
        const std::string tag = jsonString(js, "tag_name"), page = jsonString(js, "html_url");
        const int code = versionCode(tag);
        if (code <= versionCode(JucePlugin_VersionString) || page.compare(0, 19, "https://github.com/") != 0)
            return;
        {
            std::lock_guard<std::mutex> l(g_mu);
            g_url = page;
            g_asset = pickAsset(js);
        }
        g_newer = code;
    });
}

// ---- what the check found (read by the footer)

int updateNewerVersion() {
    return g_newer.load();
}

std::string updateUrl() {
    std::lock_guard<std::mutex> l(g_mu);
    return g_url;
}

std::string updateAssetUrl() {
    std::lock_guard<std::mutex> l(g_mu);
    return g_asset;
}

void updateSetAssetForTest(const std::string& url) {
    std::lock_guard<std::mutex> l(g_mu);
    g_asset = url;
}

// ---------------------------------------------------------------------------------------------------------------------
//  The download folder, kept in the plug-in settings
//  (Mac: ~/Library/Application Support/dmajorsound, Windows: %APPDATA%\dmajorsound)
// ---------------------------------------------------------------------------------------------------------------------
static std::unique_ptr<juce::PropertiesFile> settings() {
    juce::PropertiesFile::Options o;
    o.applicationName = "Binocular";
    o.folderName = "dmajorsound";
    o.filenameSuffix = "settings";
    o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile>(o);
}

// the chosen folder if it still exists, otherwise Downloads
std::string updateFolder() {
    {
        std::lock_guard<std::mutex> l(g_mu);
        if (!g_folder.empty())
            return g_folder;
    }
    juce::String f = settings()->getValue("updateFolder");
    if (f.isEmpty() || !juce::File::isAbsolutePath(f) || !juce::File(f).isDirectory())
        f = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads").getFullPathName();
    std::lock_guard<std::mutex> l(g_mu);
    g_folder = f.toStdString();
    return g_folder;
}

void setUpdateFolder(const std::string& folder, bool remember) {
    {
        std::lock_guard<std::mutex> l(g_mu);
        g_folder = folder;
    }
    if (remember) {
        auto s = settings();
        s->setValue("updateFolder", juce::String(folder));
        s->saveIfNeeded();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
//  The download: written to "<file>.part" first and renamed only when it is complete, so a half-downloaded installer
//  is never opened
// ---------------------------------------------------------------------------------------------------------------------
// the download failed: remember why, for the footer
static void fail(DownloadError code, const std::string& why) {
    // into the error log as a small error (2026-12-14, PR 1): it shows in the footer anyway, but support needs the
    // reason when a user reports that updates never arrive
    logError(LogKind::error, "update", "the download of the new version failed: " + why);
    std::lock_guard<std::mutex> l(g_mu);
    g_dl = DownloadState::failed;
    g_dlErr = code;
    g_err = why;
}

// the download itself (on its own thread): progress, a 30 s stall timeout, size check, then the rename
static void downloadNow(std::string url, std::string folder) {
    const juce::File dir(folder);
    if (!dir.isDirectory() && !dir.createDirectory())
        return fail(DownloadError::cannotWrite, "the folder " + folder + " cannot be written to");
    const juce::String name = juce::URL::removeEscapeChars(juce::String(url).fromLastOccurrenceOf("/", false, false));
    if (name.isEmpty() || name.containsAnyOf("/\\:"))
        return fail(DownloadError::serverError, "GitHub gave no file name");
    const juce::File target = dir.getChildFile(name), part = dir.getChildFile(name + ".part");
    part.deleteFile();

    auto opts = juce::URL::DownloadTaskOptions()
                    .withExtraHeaders("User-Agent: Binocular/" JucePlugin_VersionString)
                    .withUsePost(false);
    // redirects are followed (GitHub hands the file over from objects.githubusercontent.com)
    std::unique_ptr<juce::URL::DownloadTask> task = juce::URL(juce::String(url)).downloadToFile(part, opts);
    if (task == nullptr)
        return fail(DownloadError::noConnection, "no connection to GitHub");

    juce::int64 last = -1;
    auto lastChange = std::chrono::steady_clock::now();
    while (!task->isFinished()) {
        if (g_quit) {
            task.reset();
            part.deleteFile();
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        const juce::int64 got = task->getLengthDownloaded(), total = task->getTotalLength();
        {
            std::lock_guard<std::mutex> l(g_mu);
            g_prog = total > 0 ? juce::jlimit(0.0, 1.0, (double)got / (double)total) : -1.0;
        }
        const auto now = std::chrono::steady_clock::now();
        if (got != last) {
            last = got;
            lastChange = now;
        } else if (now - lastChange > std::chrono::seconds(30)) {  // nothing for 30 s: give up
            task.reset();
            part.deleteFile();
            return fail(DownloadError::stalled, "nothing came for 30 seconds");
        }
    }
    const int status = task->statusCode();
    const bool err = task->hadError();
    const juce::int64 total = task->getTotalLength(), got = task->getLengthDownloaded();
    task.reset();  // closes the file
    if (status != 0 && (status < 200 || status >= 300)) {
        part.deleteFile();
        return fail(DownloadError::serverError, "GitHub answered with error " + std::to_string(status));
    }
    if (err || got <= 0) {
        part.deleteFile();
        return fail(DownloadError::noConnection, "the connection broke off");
    }
    if ((total > 0 && part.getSize() != total) || part.getSize() < 100000) {  // incomplete, or an error page
        part.deleteFile();
        return fail(DownloadError::incomplete, "it arrived incomplete");
    }
    target.deleteFile();
    if (!part.moveFileTo(target)) {
        part.deleteFile();
        return fail(DownloadError::cannotWrite, "the folder " + folder + " cannot be written to");
    }
    std::lock_guard<std::mutex> l(g_mu);
    g_dl = DownloadState::done;
    g_prog = 1;
    g_path = target.getFullPathName().toStdString();
}

// starts a download unless one is running; a finished earlier attempt is joined first
void updateDownloadStart(bool installAfter) {
    const std::string url = updateAssetUrl(), folder = updateFolder();
    if (url.empty())
        return;
    {
        std::lock_guard<std::mutex> l(g_mu);
        if (g_dl == DownloadState::running)
            return;
        g_dl = DownloadState::running;
        g_prog = -1;
        g_err.clear();
        g_dlErr = DownloadError::none;
        g_installAfter = installAfter;
        g_installDone = false;
    }
    if (g_worker.download.joinable())
        g_worker.download.join();  // a finished earlier attempt
    g_worker.download = std::thread([url, folder] { downloadNow(url, folder); });
}

// the download's state for the footer (see UpdateCheck.h)
DownloadState updateDownloadState(double* progress, std::string* path, std::string* err) {
    std::lock_guard<std::mutex> l(g_mu);
    if (progress)
        *progress = g_prog;
    if (path)
        *path = g_path;
    if (err)
        *err = g_err;
    return g_dl;
}

DownloadError updateDownloadError() {
    std::lock_guard<std::mutex> l(g_mu);
    return g_dl == DownloadState::failed ? g_dlErr : DownloadError::none;
}

// "Download and install": once the file is there, open it (on the message thread, never on the download thread)
void updatePoll() {
    std::string open;
    {
        std::lock_guard<std::mutex> l(g_mu);
        if (g_dl == DownloadState::done && g_installAfter && !g_installDone) {
            g_installDone = true;
            open = g_path;
        }
    }
    if (!open.empty())
        openInstaller(open);
}

// ---------------------------------------------------------------------------------------------------------------------
//  Opening it: no shell, every argument passed on its own (a file name can never be read as a command)
// ---------------------------------------------------------------------------------------------------------------------
void openInstaller(const std::string& path) {
    const juce::File f(path);
    if (!f.existsAsFile())
        return;
#if JUCE_MAC
    std::thread([path] {
        const juce::String mnt = "/tmp/binocular-update";
        {
            juce::ChildProcess d;  // an earlier attempt may still be attached there
            if (d.start(juce::StringArray{"/usr/bin/hdiutil", "detach", "-quiet", mnt}, 0))
                d.waitForProcessToFinish(15000);
        }
        juce::ChildProcess a;
        bool ok = a.start(juce::StringArray{"/usr/bin/hdiutil", "attach", "-nobrowse", "-noautoopen", "-quiet",
                                            "-mountpoint", mnt, juce::String(path)},
                          0) &&
                  a.waitForProcessToFinish(60000) && a.getExitCode() == 0;
        const juce::File pkg(mnt + "/Install Binocular.pkg");
        juce::ChildProcess o;
        if (ok && pkg.existsAsFile())
            ok = o.start(juce::StringArray{"/usr/bin/open", pkg.getFullPathName()}, 0);
        else
            ok = false;
        if (!ok) {  // fall back: open the disk image in the Finder
            juce::ChildProcess o2;
            o2.start(juce::StringArray{"/usr/bin/open", juce::String(path)}, 0);
            o2.waitForProcessToFinish(10000);
        } else
            o.waitForProcessToFinish(10000);
    }).detach();
#elif JUCE_WINDOWS
    f.startAsProcess();
#else
    f.revealToUser();
#endif
}

void revealInFileBrowser(const std::string& path) {
    const juce::File f(path);
    if (f.exists())
        f.revealToUser();
}

void openWebPage(const std::string& url) {
    if (url.compare(0, 19, "https://github.com/") != 0 && url.compare(0, 24, "https://dmajorsound.com/") != 0)
        return;
    for (char ch : url)
        if (ch <= ' ' || ch == '"' || ch == '\'' || ch == '`')
            return;
    juce::URL(juce::String(url)).launchInDefaultBrowser();
}

}  // namespace bn
