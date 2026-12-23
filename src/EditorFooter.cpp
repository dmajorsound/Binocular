// =====================================================================================================================
//  Binocular - EditorFooter.cpp
//
//  The footer, the same in every dmajorsound plug-in: the error log note (when there are entries), the version, the
//  update note (when there is a newer version) and the dmajorsound mark. With it, what a click on the two notes does.
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"
#include "ErrorLog.h"
#include "Mark.h"
#include "UpdateCheck.h"

using bn::Canvas;
using bn::DownloadState;
using juce::String;

// the version line on the left
static const char* const kVersionText = "V " JucePlugin_VersionString " - developed with AI assistance";

// the red of the notes' dots, the same in every dmajorsound tool
static constexpr juce::uint32 kNoteRed = 0xF06E6E;

// the dmajorsound mark as a mask that takes any color, made once
static const juce::Image& markImage() {
    static const juce::Image mark = [] {
        juce::Image image(juce::Image::SingleChannel, bn::kMarkWidth, bn::kMarkHeight, true);
        juce::Image::BitmapData pixels(image, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < bn::kMarkHeight; y++)
            for (int x = 0; x < bn::kMarkWidth; x++)
                *pixels.getPixelPointer(x, y) =
                    (juce::uint8)(juce::CharacterFunctions::getHexDigitValue((juce::juce_wchar)bn::kMark[y][x]) * 17);
        return image;
    }();
    return mark;
}

// the mark in the theme's text color, scaled to the area
void BinocularEditor::drawMark(Canvas& c, juce::Rectangle<float> area) {
    // Clipped to its own area first (2026-12-23, performance): JUCE's software drawing lays a mask over everything that
    // may be drawn on, so this small mark was calculated for the whole window, a third of the loudness page's time.
    const juce::Graphics::ScopedSaveState clipped(c.g);
    c.g.reduceClipRegion(area.getSmallestIntegerContainer().expanded(1));

    c.colour(th.muted);
    c.g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    c.g.drawImage(markImage(), area, juce::RectanglePlacement::stretchToFit, true);
}

void BinocularEditor::drawFooter(Canvas& c) {
    const float y = uy(508 + ex);
    c.colour(th.line);
    c.hline(ux(16), uy(496 + ex), fullWidth());

    // ---- left: the error log note, then the version
    const float versionX = drawLogNote(c, ux(16), y);
    c.colour(th.dim);
    c.textL(fonts.note, kVersionText, versionX, y);

    // ---- right: the dmajorsound mark in the corner (clear of the window's resize corner), dmajorsound.com left of it
    const float w = 24 * usc, h = 16 * usc, markX = ux(656) + wx * usc - w;
    addHit(hMark, markX, y - h / 2, w, h);
    drawMark(c, juce::Rectangle<float>(markX, y - h / 2, w, h));

    const String site = "dmajorsound.com";
    const float siteRight = markX - 8 * usc;
    c.colour(th.dim);
    c.textR(fonts.note, site, siteRight, y);

    drawUpdateNote(c, siteRight - c.width(fonts.note, site) - 16 * usc, y);
}

// the dot of a note: full, or as a ring (while it blinks, or while a download fills it up)
void BinocularEditor::noteDot(Canvas& c, float cx, float cy, bool full) {
    const float r = 3.5f * usc;
    c.colour(kNoteRed, th.glow);  // softer in the dark room (why: Theme::glow)
    if (full)
        c.disc(cx, cy, r);
    else
        c.ring(cx, cy, r, c.hair * 1.5f);
}

// the red of a note's words, readable on dark and on white
juce::uint32 BinocularEditor::noteTextColour() const {
    return th.dark ? 0xFF7A6E : 0xC8423B;
}

// The error log, at the left before the version (only when it has entries). It keeps quiet during work: small errors
// (a failed update download, unreadable project settings) only show a grey dot and "Log". Serious problems (a crash,
// an exception) show a red dot and "1 problem"; the dot blinks slowly for 10 s when the problem is found (or the window
// opens with it), then stays red until the menu has been opened. A click opens the menu. Returns where the version
// text goes.
// History (Bernd's wishes, PR 1, 2026-12-14): first right of the footer next to the dmajorsound mark, blinking for
// every new entry; moved here "left of the version number, not next to the logo"; then "only blink for serious
// problems, it must not distract while working": hence grey for small errors and a blink limited to 10 s (rejected:
// blinking until clicked, which keeps pulling the eye during a mix).
float BinocularEditor::drawLogNote(Canvas& c, float x, float y) {
    if (bn::logCount() == 0)
        return x;
    const int severe = bn::logUnseenSevere();
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (severe > lastSevere)
        blinkUntil = now + 10000;
    lastSevere = severe;

    const String text = severe > 0 ? bn::counted(severe, "problem", "problems") : String("Log");
    const float w = c.width(fonts.note, text), dotX = x + 3.5f * usc;
    addHit(hLog, x - 4 * usc, y - 9 * usc, w + 19 * usc, 18 * usc);
    if (severe > 0) {
        const bool blinkedOff = now < blinkUntil && (int)std::floor(now / 800.0) % 2 == 1;  // every other 0.8 s
        noteDot(c, dotX, y, !blinkedOff);
        c.colour(noteTextColour(), th.glow);
    } else {
        const bool hot = hover == hLog;
        c.colour(hot ? th.text : th.muted);
        c.disc(dotX, y, 3.5f * usc * 0.8f);
        c.colour(hot ? th.text : th.dim);
    }
    c.textL(fonts.note, text, x + 11 * usc, y);
    return x + 11 * usc + w + 14 * usc;
}

// A newer Binocular (as in OLAAF 0.8.7), right-aligned at right, a light red dot:
//   "x.y.z is out" (blinks) - click downloads and installs; "Downloading x.y.z ... 42%" (a ring);
//   "x.y.z downloaded" - click installs; "Download failed" - click tries again. Right-click: the menu.
void BinocularEditor::drawUpdateNote(Canvas& c, float right, float y) {
    const int newer = bn::updateNewerVersion();
    if (newer <= 0)
        return;
    const String version = bn::versionText(newer);
    double progress = 0;
    String text;
    bool full = true;
    switch (bn::updateDownloadState(&progress, nullptr)) {
    case DownloadState::running:
        text = "Downloading " + version + " " + bn::ellipsis() +
               (progress >= 0 ? " " + bn::whole(progress * 100) + "%" : String());
        full = progress >= 0.5;
        break;
    case DownloadState::done:
        text = version + " downloaded";
        break;
    case DownloadState::failed:
        text = "Download failed";
        break;
    case DownloadState::idle:
        text = version + " is out";
        full = (int)std::floor(juce::Time::getMillisecondCounterHiRes() / 700.0) % 2 == 0;  // blinks every 0.7 s
        break;
    }

    const float w = c.width(fonts.note, text), x = right - w - 11 * usc;
    addHit(hUpdate, x - 4 * usc, y - 9 * usc, w + 19 * usc, 18 * usc);
    noteDot(c, x + 3.5f * usc, y, full);
    c.colour(noteTextColour(), th.glow);
    c.textL(fonts.note, text, x + 11 * usc, y);
}

// =====================================================================================================================
//  The update note's clicks
// =====================================================================================================================

// A click on the update note: download and install (or install what is already there, or try again). Without an
// installer for this system it opens the release page instead.
void BinocularEditor::updateClick() {
    if (bn::updateNewerVersion() <= 0)
        return;
    std::string path;
    const DownloadState state = bn::updateDownloadState(nullptr, &path);
    if (bn::updateAssetUrl().empty())
        bn::openWebPage(bn::updateUrl());
    else if (state == DownloadState::done)
        bn::openInstaller(path);
    else if (state != DownloadState::running)
        bn::updateDownloadStart(true);
}

// a right-click: download and install, download only, where to, what's new
void BinocularEditor::updateMenu() {
    if (bn::updateNewerVersion() <= 0)
        return;

    enum Command {
        downloadAndInstall = 1,
        downloadOnly,
        install,
        reveal,
        chooseFolder,
        whatsNew
    };

    std::string path;
    const DownloadState state = bn::updateDownloadState(nullptr, &path);
    const bool running = state == DownloadState::running;

    // the entries: once downloaded, install or show the file; otherwise the two ways to download
    juce::PopupMenu m;
    if (state == DownloadState::done) {
        m.addItem(install, "Install now");
#if JUCE_MAC
        m.addItem(reveal, "Show in Finder");
#else
        m.addItem(reveal, "Show in Explorer");
#endif
    } else {
        const bool possible = !bn::updateAssetUrl().empty() && !running;
        m.addItem(downloadAndInstall, "Download and install", possible);
        m.addItem(downloadOnly, "Download only (install later)", possible);
    }
    m.addSeparator();
    const juce::File folder{String(bn::updateFolder())};
    const String folderName =
        folder.getFileName().isNotEmpty() ? folder.getFileName() : folder.getFullPathName();  // the name, or a root
    m.addItem(chooseFolder, "Download to: " + folderName + " " + bn::ellipsis(), !running);
    m.addItem(whatsNew, "What's new (release page)");

    // the answer arrives later; the window may be closed by then, hence the SafePointer
    juce::Component::SafePointer<BinocularEditor> safe(this);
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition(), [safe, path, folder](int command) {
        switch (command) {
        case downloadAndInstall:
        case downloadOnly:
            bn::updateDownloadStart(command == downloadAndInstall);
            break;
        case install:
            bn::openInstaller(path);
            break;
        case reveal:
            bn::revealInFileBrowser(path);
            break;
        case chooseFolder:
            if (safe != nullptr)
                safe->chooseUpdateFolder(folder);
            break;
        case whatsNew:
            bn::openWebPage(bn::updateUrl());
            break;
        default:
            break;
        }
    });
}

// asks where updates are downloaded to
void BinocularEditor::chooseUpdateFolder(const juce::File& current) {
    chooser = std::make_unique<juce::FileChooser>("Binocular: choose where updates are downloaded to", current);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                         [](const juce::FileChooser& fc) {
                             const juce::File folder = fc.getResult();
                             if (folder.isDirectory())
                                 bn::setUpdateFolder(folder.getFullPathName().toStdString());
                         });
}

// =====================================================================================================================
//  The error log's clicks
// =====================================================================================================================

// "Binocular-errors-2026-12-23"
static String logFileStem() {
    return "Binocular-errors-" + juce::Time::getCurrentTime().formatted("%Y-%m-%d");
}

// The error log's menu. Opening it counts as having seen the entries: the dot stops blinking.
void BinocularEditor::logMenu() {
    enum Command {
        exportFile = 1,
        sendToSupport,
        clearLog
    };

    const int count = bn::logCount();
    bn::logMarkSeen();
    juce::PopupMenu m;
    m.addSectionHeader("Error log: " + bn::counted(count, "entry", "entries"));
    m.addItem(exportFile, "Export log as a file " + bn::ellipsis());
    m.addItem(sendToSupport, "Send to support (" + String(bn::kSupportAddress) + ") " + bn::ellipsis());
    m.addSeparator();
    m.addItem(clearLog, "Clear the log", count > 0);

    juce::Component::SafePointer<BinocularEditor> safe(this);
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition(), [safe](int command) {
        if (safe == nullptr)
            return;
        if (command == exportFile)
            safe->logExportFile();
        else if (command == sendToSupport)
            safe->logSendSupport();
        else if (command == clearLog)
            bn::logClear();
    });
}

// writes the log to a file; false, with a message to the user, if it cannot be written
bool BinocularEditor::writeLog(const juce::File& file, const std::string& format) {
    if (bn::logExport(file.getFullPathName().toStdString(), format, hostName()))
        return true;
    showProblem("The error log could not be saved to " + file.getFullPathName() + ".");
    return false;
}

// "Export log as a file": asks where, then writes it
void BinocularEditor::logExportFile() {
    const juce::File start =
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile(logFileStem() + ".txt");
    chooser = std::make_unique<juce::FileChooser>("Binocular: export the error log", start, "*.txt");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [format = formatName()](const juce::FileChooser& fc) {
                             if (fc.getResult() != juce::File())
                                 writeLog(fc.getResult(), format);
                         });
}

// "Send to support": the log is saved to the desktop and shown in the Finder / Explorer, then the mail program opens
// a mail to support@dmajorsound.com that asks to attach it. Nothing is sent until the user sends that mail.
// Why to the desktop (2026-12-14, PR 1): the mail program needs the file attached by hand, and the desktop is where a
// user finds it again; the file window shows it right away.
void BinocularEditor::logSendSupport() {
    const juce::File file = desktopFolder().getNonexistentChildFile(logFileStem(), ".txt");
    const std::string format = formatName();
    if (!writeLog(file, format))
        return;
    bn::revealInFileBrowser(file.getFullPathName().toStdString());
    juce::Process::openDocument(String(bn::logMailLink(file.getFileName().toStdString(), format, hostName())), {});
}
