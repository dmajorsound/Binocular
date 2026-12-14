// =====================================================================================================================
//  Binocular - tests/errorlog.cpp
//
//  Self-test of the error log (src/ErrorLog.*), in a home folder of its own: a crash left behind by an earlier session
//  is found, repeats are skipped, "seen" works, the export holds no home path, the mail link is well formed, clear
//  empties. Usage: BinocularLogTest   (exit code 0: all passed)
// =====================================================================================================================

#include "ErrorLog.h"
#include <juce_core/juce_core.h>
#include <cstdio>
#include <cstdlib>

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

int main() {
    // a fresh home folder, so the real log is never touched
    const juce::File home = juce::File::createTempFile("bnlog");
    home.createDirectory();
#if JUCE_WINDOWS
    _putenv_s("APPDATA", home.getFullPathName().toRawUTF8());
    _putenv_s("USERPROFILE", home.getFullPathName().toRawUTF8());
#else
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
#endif
    const juce::File appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    const juce::File dir = appData.getChildFile("Application Support/dmajorsound/Binocular");
#else
    const juce::File dir = appData.getChildFile("dmajorsound/Binocular");
#endif
    // Windows takes the folder from the system, not from APPDATA: there the test only runs on the (throwaway) build
    // machine, where it starts from an empty folder
    if (!appData.isAChildOf(home)) {
        if (std::getenv("CI") == nullptr) {
            std::printf(
                "skipped: the log folder cannot be separated from the real one here (runs on the build server)\n");
            return 0;
        }
        dir.deleteRecursively();
    }

    // a "running" note of a process that no longer exists: that session crashed
    dir.getChildFile("running").createDirectory();
    const juce::File stale = dir.getChildFile("running/999999-dead.run");
    stale.replaceWithText("REAPER\n2026-01-01T10:00:00.000+01:00\n1.3.2\n");

    const juce::File userHome = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
    bn::logStart("TestHost");
    check(bn::logCount() == 1, "a crash of an earlier session is found");
    check(!stale.exists(), "its note is removed");
    check(dir.getChildFile("running").findChildFiles(juce::File::findFiles, false, "*.run").size() == 1,
          "this session put down its own note");

    bn::logError(bn::LogKind::error, "update",
                 "download failed: the folder " + userHome.getChildFile("Downloads").getFullPathName().toStdString() +
                     " cannot be written to");
    bn::logError(bn::LogKind::error, "update",
                 "download failed: the folder " + userHome.getChildFile("Downloads").getFullPathName().toStdString() +
                     " cannot be written to");
    check(bn::logCount() == 2, "a repeat within 10 s is skipped");
    check(bn::logUnseen() == 2, "both entries are new");
    check(bn::logUnseenSevere() == 1, "only the crash is serious, the failed download is not");
    bn::logMarkSeen();
    check(bn::logUnseen() == 0, "after looking, nothing is new");

    bn::logFromAudioThread(bn::kAudioException);
    bn::logPoll();
    check(bn::logCount() == 3 && bn::logUnseen() == 1, "an exception on the audio thread is written later");
    check(bn::logUnseenSevere() == 1, "an exception counts as a serious problem");

    const juce::File out = home.getChildFile("export.txt");
    check(bn::logExport(out.getFullPathName().toStdString(), "VST3", "TestHost"), "the export is written");
    const juce::String text = out.loadFileAsString();
    std::printf("---- export ----\n%s----------------\n", text.toRawUTF8());
    check(text.contains("Binocular error log") && text.contains("CRASH") && text.contains("REAPER"),
          "the export has the header and the crash");
    check(!text.contains(userHome.getFullPathName()), "the export holds no home path");

    const std::string mail = bn::logMailLink("export.txt", "VST3", "TestHost");
    check(mail.rfind("mailto:support@dmajorsound.com?subject=", 0) == 0, "the mail goes to support");
    check(mail.find(' ') == std::string::npos && mail.find('\n') == std::string::npos, "the mail link is escaped");
    check(mail.size() < 2000, "the mail link is short enough for every mail program");

    bn::logClear();
    check(bn::logCount() == 0, "clear empties the log");

    home.deleteRecursively();
    std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
