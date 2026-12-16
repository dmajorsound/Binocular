// =====================================================================================================================
//  Binocular - ErrorLog.cpp
//
//  The error log (see ErrorLog.h). In the order of this file: where the files lie, reading and writing the log,
//  entries from the audio thread, the "running" notes that reveal crashes, and the report and mail for support.
// =====================================================================================================================

#include "ErrorLog.h"

#include <juce_core/juce_core.h>
#include <atomic>
#include <mutex>
#include <vector>

#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <signal.h>
#include <unistd.h>
#endif

#ifndef JucePlugin_VersionString
#define JucePlugin_VersionString "0.0.0"
#endif

namespace bn {

const char* const kSupportAddress = "support@dmajorsound.com";

// the log keeps the newest entries only: when it grows past kMaxEntries it is cut back to kKeepEntries
// (2026-12-14, PR 1: a log that grows without end would never be cleared by most users; 300 lines are a few dozen KB
// and still cover weeks of real problems)
static constexpr int kMaxEntries = 300, kKeepEntries = 200;
// one session writes at most this many entries (a fault that repeats every frame must not fill the disk)
static constexpr int kMaxPerSession = 100;

// ---- state (guarded by g_mu)
struct Entry {
    juce::int64 ms;    // when, in milliseconds since 1970
    std::string line;  // the line as it stands in the file
};

static std::mutex g_mu;
static std::vector<Entry> g_entries;
static juce::int64 g_seenMs = 0;  // entries up to this time have been seen
static juce::Time g_fileTime;     // the log file's time when we last read or wrote it
static double g_lastCheck = 0;    // when logPoll last looked at the file (ms counter)
static int g_written = 0;         // entries written in this session
static std::string g_lastWhat;    // the last entry's text, to skip repeats
static juce::int64 g_lastWhatMs = 0;
static std::atomic<bool> g_started{false};
static std::atomic<int> g_audioFlags{0};  // bits set by the audio thread, written by logPoll

// ---------------------------------------------------------------------------------------------------------------------
//  Where the files lie
//  Mac: ~/Library/Application Support/dmajorsound/Binocular, Windows: %APPDATA%\dmajorsound\Binocular,
//  Linux: ~/.config/dmajorsound/Binocular
// ---------------------------------------------------------------------------------------------------------------------
static juce::File folder() {
    auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    base = base.getChildFile("Application Support");
#endif
    return base.getChildFile("dmajorsound").getChildFile("Binocular");
}

static juce::File logFile() {
    return folder().getChildFile("Binocular-errors.log");
}

static juce::File seenFile() {
    return folder().getChildFile("Binocular-errors.seen");
}

static juce::File runningFolder() {
    return folder().getChildFile("running");
}

// ---------------------------------------------------------------------------------------------------------------------
//  Reading and writing
// ---------------------------------------------------------------------------------------------------------------------

// no personal data: the home folder (which carries the user's name) is written as ~, line breaks become spaces
static std::string clean(const std::string& s) {
    juce::String t = juce::String::fromUTF8(s.c_str());
    const juce::String home = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getFullPathName();
    if (home.length() > 1)
        t = t.replace(home, "~", true);
    t = t.replaceCharacters("\r\n\t", "   ").trim();
    if (t.length() > 400)
        t = t.substring(0, 400) + "...";
    return t.toStdString();
}

// the time at the start of a line ("2026-12-14T08:55:12.345+01:00  ..."), 0 if there is none
static juce::int64 lineTime(const juce::String& line) {
    const juce::String iso = line.upToFirstOccurrenceOf(" ", false, false);
    if (iso.length() < 19)
        return 0;
    return juce::Time::fromISO8601(iso).toMilliseconds();
}

// (g_mu held) reads the log and the "seen" mark from disk
static void readFiles() {
    g_entries.clear();
    const juce::File f = logFile();
    juce::StringArray lines;
    if (f.existsAsFile())
        f.readLines(lines);
    for (const auto& l : lines)
        if (l.trim().isNotEmpty())
            g_entries.push_back({lineTime(l), l.toStdString()});
    g_fileTime = f.getLastModificationTime();
    g_seenMs = seenFile().loadFileAsString().trim().getLargeIntValue();
}

// (g_mu held) writes the whole log again (after cutting it back or clearing it)
static void rewrite() {
    const juce::File f = logFile();
    folder().createDirectory();
    juce::String all;
    for (const auto& e : g_entries)
        all << juce::String::fromUTF8(e.line.c_str()) << "\n";
    f.replaceWithText(all, false, false, "\n");
    g_fileTime = f.getLastModificationTime();
}

// (g_mu held) one line onto the end of the file
static void append(const Entry& e) {
    g_entries.push_back(e);
    folder().createDirectory();
    const juce::File f = logFile();
    if ((int)g_entries.size() > kMaxEntries) {
        g_entries.erase(g_entries.begin(), g_entries.end() - kKeepEntries);
        rewrite();
        return;
    }
    juce::FileOutputStream os(f);  // appends to an existing file
    if (os.openedOk()) {
        os << juce::String::fromUTF8(e.line.c_str()) << "\n";
        os.flush();
    }
    g_fileTime = f.getLastModificationTime();
}

void logError(LogKind kind, const std::string& where, const std::string& what) {
    const std::string text = clean(what);
    std::lock_guard<std::mutex> l(g_mu);
    // every entry a little later than all before it and than the "seen" mark, so a new one always counts as new
    // (2026-12-14, found by the self-test in PR 1: two entries in the same millisecond as the "seen" mark were not
    // counted as new, and the footer did not show them)
    juce::int64 ms = juce::jmax(juce::Time::currentTimeMillis(), g_seenMs + 1);
    for (const auto& e : g_entries)
        ms = juce::jmax(ms, e.ms + 1);
    const juce::Time now(ms);
    // the same message again within 10 s: once is enough (a fault that repeats every block or frame would otherwise
    // push every other entry out of the log)
    if (text == g_lastWhat && now.toMilliseconds() - g_lastWhatMs < 10000)
        return;
    if (g_written >= kMaxPerSession)
        return;
    g_lastWhat = text;
    g_lastWhatMs = now.toMilliseconds();
    g_written++;
    const char* k = kind == LogKind::crash ? "CRASH" : kind == LogKind::bug ? "BUG  " : "ERROR";
    const juce::String line = now.toISO8601(true) + "  " + k + "  " + JucePlugin_VersionString + "  " +
                              juce::String(clean(where)) + ": " + juce::String::fromUTF8(text.c_str());
    append({now.toMilliseconds(), line.toStdString()});
}

// ---------------------------------------------------------------------------------------------------------------------
//  Entries from the audio thread: a bit is set there, the text is written here
// ---------------------------------------------------------------------------------------------------------------------
// Why only a bit (2026-12-14, PR 1): the audio thread must never wait for a lock or a file, or the DAW's audio drops
// out. Rejected: writing from the audio thread, or a lock-free text queue (more code than this one case needs).
void logFromAudioThread(int code) {
    g_audioFlags.fetch_or(code, std::memory_order_relaxed);
}

void logPoll() {
    const int flags = g_audioFlags.exchange(0);
    if (flags & kAudioException)
        logError(LogKind::bug, "audio", "an unexpected exception in the audio processing (the block was skipped)");

    // another DAW (another process) may have written to the log: read it again, about once a second
    const double t = juce::Time::getMillisecondCounterHiRes();
    std::lock_guard<std::mutex> l(g_mu);
    if (t - g_lastCheck < 1000)
        return;
    g_lastCheck = t;
    const juce::File f = logFile();
    const juce::Time ft = f.existsAsFile() ? f.getLastModificationTime() : juce::Time();
    if (ft != g_fileTime)
        readFiles();
}

int logCount() {
    std::lock_guard<std::mutex> l(g_mu);
    return (int)g_entries.size();
}

int logUnseen() {
    std::lock_guard<std::mutex> l(g_mu);
    int n = 0;
    for (const auto& e : g_entries)
        if (e.ms > g_seenMs)
            n++;
    return n;
}

// a crash or an exception (written as "BUG" by logException and the audio / drawing guards).
// Found by the kind written in the line, so entries written by an older or another Binocular count the same way.
static bool severe(const std::string& line) {
    return line.find("  CRASH  ") != std::string::npos || line.find("  BUG  ") != std::string::npos;
}

int logUnseenSevere() {
    std::lock_guard<std::mutex> l(g_mu);
    int n = 0;
    for (const auto& e : g_entries)
        if (e.ms > g_seenMs && severe(e.line))
            n++;
    return n;
}

void logMarkSeen() {
    std::lock_guard<std::mutex> l(g_mu);
    juce::int64 last = g_seenMs;
    for (const auto& e : g_entries)
        last = juce::jmax(last, e.ms);
    if (last == g_seenMs)
        return;
    g_seenMs = last;
    folder().createDirectory();
    seenFile().replaceWithText(juce::String(last));
}

void logClear() {
    std::lock_guard<std::mutex> l(g_mu);
    g_entries.clear();
    rewrite();
}

// ---------------------------------------------------------------------------------------------------------------------
//  Crashes: a "running" note per loaded Binocular (one per plug-in module in a process), removed at a normal unload
// ---------------------------------------------------------------------------------------------------------------------
static int processId() {
#if JUCE_WINDOWS
    return (int)GetCurrentProcessId();
#else
    return (int)getpid();
#endif
}

// is a process with this id still running?
static bool processAlive(int pid) {
    if (pid <= 0)
        return false;
#if JUCE_WINDOWS
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (h == nullptr)
        return GetLastError() == ERROR_ACCESS_DENIED;  // it exists, it just isn't ours
    DWORD code = 0;
    const bool alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
    CloseHandle(h);
    return alive;
#else
    return kill((pid_t)pid, 0) == 0 || errno == EPERM;
#endif
}

// this session's note; removed when the plug-in module is unloaded (also when the DAW quits normally)
static struct RunningNote {
    juce::File file;

    ~RunningNote() {
        if (file != juce::File())
            file.deleteFile();
    }
} g_note;

void logStart(const std::string& host) {
    if (g_started.exchange(true))
        return;
    {
        std::lock_guard<std::mutex> l(g_mu);
        readFiles();
        g_lastCheck = juce::Time::getMillisecondCounterHiRes();
    }

    // notes left behind by sessions whose process is gone: those sessions ended abruptly
    const juce::File dir = runningFolder();
    dir.createDirectory();
    for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*.run")) {
        const int pid = f.getFileNameWithoutExtension().upToFirstOccurrenceOf("-", false, false).getIntValue();
        if (processAlive(pid))
            continue;  // still running (another DAW, or another plug-in format of Binocular in this one)
        juce::StringArray info;
        f.readLines(info);
        const juce::String who = info.size() > 0 && info[0].isNotEmpty() ? info[0] : juce::String("the DAW");
        const juce::String since = info.size() > 1 ? info[1] : juce::String();
        const juce::String ver = info.size() > 2 ? info[2] : juce::String();
        logError(LogKind::crash, "session",
                 ("The last session (" + who + (ver.isNotEmpty() ? ", Binocular " + ver : juce::String()) +
                  (since.isNotEmpty() ? ", started " + since : juce::String()) +
                  ") did not end normally: the DAW crashed or was force-quit while Binocular was loaded.")
                     .toStdString());
        f.deleteFile();
    }

    // this session's note: "<process id>-<random>.run" with the DAW, the start time and the version
    const juce::File note = dir.getChildFile(juce::String(processId()) + "-" +
                                             juce::String::toHexString(juce::Random().nextInt()) + ".run");
    if (note.replaceWithText(juce::String(clean(host)) + "\n" + juce::Time::getCurrentTime().toISO8601(true) + "\n" +
                             JucePlugin_VersionString + "\n"))
        g_note.file = note;
}

// ---------------------------------------------------------------------------------------------------------------------
//  The report and the mail for support
// ---------------------------------------------------------------------------------------------------------------------
static juce::String header(const std::string& format, const std::string& host) {
    juce::String s;
    s << "Binocular error log\n";
    s << "Binocular " << JucePlugin_VersionString << " (" << juce::String(format) << ")\n";
    s << "DAW: " << juce::String(clean(host)) << "\n";
    s << "System: " << juce::SystemStats::getOperatingSystemName() << ", "
      << (juce::SystemStats::isOperatingSystem64Bit() ? "64-bit" : "32-bit") << ", "
#if JUCE_ARM
      << "ARM"
#else
      << "Intel/AMD"
#endif
      << ", " << juce::SystemStats::getNumCpus() << " cores, " << juce::SystemStats::getMemorySizeInMegabytes()
      << " MB\n";
    s << "Exported: " << juce::Time::getCurrentTime().toISO8601(true) << "\n";
    return s;
}

std::string logReport(const std::string& format, const std::string& host) {
    juce::String s = header(format, host);
    std::lock_guard<std::mutex> l(g_mu);
    s << "Entries: " << (int)g_entries.size() << "\n\n";
    for (const auto& e : g_entries)
        s << juce::String::fromUTF8(e.line.c_str()) << "\n";
    if (g_entries.empty())
        s << "(no entries)\n";
    return s.toStdString();
}

std::string logRecent(size_t maxChars) {
    std::lock_guard<std::mutex> l(g_mu);
    std::string out;
    for (auto it = g_entries.rbegin(); it != g_entries.rend(); ++it) {
        if (out.size() + it->line.size() + 1 > maxChars)
            break;
        out = it->line + "\n" + out;
    }
    return out;
}

bool logExport(const std::string& path, const std::string& format, const std::string& host) {
    const juce::File f(juce::String::fromUTF8(path.c_str()));
    f.getParentDirectory().createDirectory();
    return f.replaceWithText(juce::String::fromUTF8(logReport(format, host).c_str()), false, false, "\n");
}

// percent-encodes everything but letters, digits and - _ . ~ (mail programs read %20 as a space, but not +)
static std::string mailEscape(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const char c : s) {
        const auto ch = (unsigned char)c;
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' ||
            ch == '_' || ch == '.' || ch == '~')
            out += (char)ch;
        else if (ch == '\n')
            out += "%0D%0A";
        else {
            out += '%';
            out += hex[ch >> 4];
            out += hex[ch & 15];
        }
    }
    return out;
}

// Why the mail holds no log entries (2026-12-14, PR 1): some mail programs cut mailto links at about 2000 characters,
// and Windows limits the length of what can be opened. The file is attached instead; the mail only says what it is
// and leaves room for "what I was doing". Rejected: the whole log in the mail text (cut off or not opening at all).
std::string logMailLink(const std::string& fileName, const std::string& format, const std::string& host) {
    const std::string subject = std::string("Binocular ") + JucePlugin_VersionString + " error log";
    std::string body = "Hello dmajorsound support,\n\n"
                       "please find the Binocular error log attached (the file " +
                       fileName +
                       ", it has just been saved and is shown in a file window).\n\n"
                       "What I was doing when it happened:\n\n\n\n"
                       "--\n" +
                       header(format, host).toStdString();
    return std::string("mailto:") + kSupportAddress + "?subject=" + mailEscape(subject) + "&body=" + mailEscape(body);
}

}  // namespace bn
