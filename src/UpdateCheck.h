// =====================================================================================================================
//  Binocular - UpdateCheck.h
//
//  Is there a newer Binocular, and getting it (the same way as OLAAF 0.8.7):
//    - once per host session, a background thread asks GitHub for the newest release
//    - if it is newer, the footer shows an update note; a click downloads the installer for this system into a folder
//      (default: Downloads) and opens it
//    - without a connection nothing happens and nothing is shown: the plug-in never waits for the network
//
//  Everything here is plain functions with internal state, safe to call from the message thread.
// =====================================================================================================================

#pragma once

#include <string>

namespace bn {

// starts the check (only the first call does anything)
void updateCheckStart();
// 0: nothing (yet); otherwise the newer version as major*10000 + minor*100 + patch
int updateNewerVersion();
// the GitHub page of that release
std::string updateUrl();
// the installer for this system on GitHub (empty: none, e.g. on Linux; then a click opens the release page)
std::string updateAssetUrl();

// the download folder (remembered in the plug-in settings; default ~/Downloads or %USERPROFILE%\Downloads)
std::string updateFolder();
void setUpdateFolder(const std::string& folder, bool remember = true);

// downloads the installer in the background; installAfter: open it as soon as it is there
void updateDownloadStart(bool installAfter);

enum class DownloadState {
    idle,
    running,
    done,   // the file is there (path)
    failed  // updateDownloadError() says why; err: the same in words, for the log
};

// each pointer may be left out; progress: 0..1, or -1 while the size is unknown
DownloadState updateDownloadState(double* progress = nullptr, std::string* path = nullptr, std::string* err = nullptr);

enum class DownloadError {
    none,
    noConnection,
    serverError,  // GitHub answered with an error
    stalled,      // nothing came for 30 seconds
    incomplete,
    cannotWrite  // the download folder cannot be written to
};

// why the last download failed
DownloadError updateDownloadError();
// called regularly on the message thread: opens the installer once a "download and install" has arrived
void updatePoll();

// opens the downloaded installer: Mac - the .dmg is attached and "Install Binocular.pkg" opened; Windows - the setup
void openInstaller(const std::string& path);
// shows the file in the Finder / Explorer
void revealInFileBrowser(const std::string& path);
// opens a github.com or dmajorsound.com page in the browser
void openWebPage(const std::string& url);

// for the self-test in the GitHub build: download this asset instead of the newest one
void updateSetAssetForTest(const std::string& url);

}  // namespace bn
