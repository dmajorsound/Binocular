// =====================================================================================================================
//  Binocular - ErrorLog.h
//
//  The error log: app errors, bugs and crashes, kept in a small text file so they can be sent to support.
//
//    - Errors (e.g. a failed update download), bugs (an exception, a reading that is not a number) and crashes are
//      written as one line each to Binocular-errors.log
//      (Mac: ~/Library/Application Support/dmajorsound/Binocular, Windows: %APPDATA%\dmajorsound\Binocular).
//    - Crashes: while Binocular is loaded, a small "running" note lies next to the log; a normal unload removes it.
//      A note left behind by a process that no longer runs means that session ended abruptly (the DAW crashed or was
//      force-quit); the next Binocular finds it and writes a crash entry.
//    - The footer shows a blinking dot left of the version while there are entries not yet seen; its menu
//      exports the log as a file or prepares a mail to support@dmajorsound.com.
//    - Nothing is ever sent by itself. The log holds no names, no computer name and no paths with the user's name
//      (the home folder is written as ~).
//
//  logError may be called from any thread except the audio thread; the audio thread uses logFromAudioThread.
// =====================================================================================================================

#pragma once

#include <string>

namespace bn {

// what kind of entry
enum class LogKind {
    error,
    bug,
    crash
};

// once per process (later calls do nothing): opens the log, checks for sessions that ended abruptly, puts down the
// "running" note of this session. host: the DAW's name, for crash entries.
void logStart(const std::string& host);

// one entry: where it happened (a short word, e.g. "update") and what happened, in words
void logError(LogKind kind, const std::string& where, const std::string& what);

// the same from the audio thread: no locks, no files; the entry is written later by logPoll (code: see ErrorLog.cpp)
void logFromAudioThread(int code);

enum {
    kAudioException = 1
};

// writes what the audio thread reported; re-reads the file if another DAW wrote to it. Not on the audio thread.
void logPoll();

// entries in the log, and those not yet seen (newer than the last logMarkSeen)
int logCount();
int logUnseen();
// of those, the serious ones (crashes and exceptions): only these make the footer note blink
int logUnseenSevere();
void logMarkSeen();

// the log as text for support: a short header (Binocular version, format, DAW, system) and every entry
std::string logReport(const std::string& format, const std::string& host);
// the last entries only (for the mail text), at most maxChars
std::string logRecent(size_t maxChars);
// writes logReport to a file; false if it cannot be written
bool logExport(const std::string& path, const std::string& format, const std::string& host);
// empties the log
void logClear();

// the support address and a ready mail (mailto: link) that asks to attach the exported file
extern const char* const kSupportAddress;
std::string logMailLink(const std::string& fileName, const std::string& format, const std::string& host);

}  // namespace bn
