#include "SoberManager.hpp"
#include <Geode/Geode.hpp>
#include <asp/fs/Path.hpp>
#include <asp/fs/fs.hpp>
#include "Utils.hpp"
#include "WaitingPopup.hpp"
#include "Server.hpp"

using namespace geode::prelude;

std::string SoberManager::getLinuxPath(std::string_view path) {
    using wine_get_unix_file_name_t = char* (CDECL*)(LPCWSTR);
    static const auto fn = reinterpret_cast<wine_get_unix_file_name_t>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "wine_get_unix_file_name"));
    if (!fn) return "";

    return fn(utils::string::utf8ToWide(path).c_str());
}

void SoberManager::runCommand(const std::string& cmd) {
    STARTUPINFOA si{};
    PROCESS_INFORMATION pi{};

    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    if (!CreateProcessA(
            nullptr,
            const_cast<char*>(cmd.c_str()),
            nullptr, nullptr,
            FALSE,
            CREATE_NO_WINDOW,
            nullptr,
            nullptr,
            &si,
            &pi
        )) {
    } else {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
}

void SoberManager::createTempDir() {
    auto path = fmt::format("/tmp/{}", Mod::get()->getID());

    if (!asp::fs::exists(path)) {
        auto tmpDirRes = utils::file::createDirectoryAll(path);
        if (!tmpDirRes) return log::error("Failed to create {} directory", path);
    }
}

void SoberManager::startScript() {
    createTempDir();

    auto modID = Mod::get()->getID();

    // .exe extension required for wine to launch it without it itself being marked executable
    auto bridgeStartDir = fmt::format("/tmp/{}/bridge-start.exe", modID);

    std::string bridgeStartScript = 
R"script(#!/bin/bash

export PATH=$PATH:/usr/bin

BINARY="$1"
shift

SAVE="$1"

chmod +x "$BINARY"

{
"$BINARY"
echo "exit_code=$?"
} > "latest_bridge_log.txt" 2>&1

)script";

    auto res = utils::file::writeString(bridgeStartDir, bridgeStartScript);
    if (!res) log::error("failed to write starter script");

    auto bridgeDir = getLinuxPath(fmt::format("geode\\resources\\{}\\bridge", modID));
    auto saveDir = getLinuxPath(Mod::get()->getSaveDir().string());

    runCommand(fmt::format("\"{}\" \"{}\" \"{}\"", bridgeStartDir, bridgeDir, saveDir));
}

std::string SoberManager::generateExtensionString(std::vector<utils::file::FilePickOptions::Filter> filters, bool addAllFiles) {
    utils::StringBuffer<> filterString;

    bool firstFilter = true;

    for (const auto& filter : filters) {
        if (!firstFilter) {
            filterString.append(";");
        }
        firstFilter = false;

        filterString.append("{}:", filter.description);

        bool firstExtension = true;
        for (const auto& extension : filter.files) {
            if (!firstExtension) {
                filterString.append(",");
            }
            firstExtension = false;
            filterString.append(extension);
        }
    }

    if (!firstFilter) {
        filterString.append(";");
    }

    if (addAllFiles) {
        filterString.append("All Files:*");
    }

    return filterString.str();
}

void SoberManager::pickFile(const std::string& startPath, file::PickMode mode, bool isMultiple, const std::vector<utils::file::FilePickOptions::Filter>& filters, bool addAllFiles, ZStringView title) {
    auto id = fmt::format("alphalaneous_sobriety_{}", m_id);
    m_id++;
    m_pickerMode = mode;
    m_isMultipleFiles = isMultiple;
    
    matjson::Value json;
    json["type"] = "file_picker";
    json["id"] = id;

    if (mode == file::PickMode::OpenFolder) {
        json["title"] = title.empty() ? "Select a folder" : title;
        json["isDirectory"] = true;
        json["action"] = "pick";
    }
    else if (mode == file::PickMode::OpenFile){
        if (isMultiple) {
            json["title"] = title.empty() ? "Select files" : title;
        }
        else {
            json["title"] = title.empty() ? "Select a file" : title;
        }
        json["action"] = "pick";
    }
    else if (mode == file::PickMode::SaveFile) {
        json["title"] = title.empty() ? "Save..." : title;
        json["action"] = "save";
        json["name"] = asp::fs::Path(startPath).filename()->string();
    }

    json["isMultiple"] = isMultiple;
    json["directory"] = startPath;
    json["filters"] = generateExtensionString(filters, addAllFiles);

    Server::get()->sendMessage(json.dump());
}

void SoberManager::browseFiles(const std::string& startPath) {
    matjson::Value json;
    json["type"] = "file_picker";
    json["directory"] = startPath;
    json["action"] = "browse";

    Server::get()->sendMessage(json.dump());
}

void SoberManager::onFilePicked(const std::vector<std::string>& items) {
    m_path = asp::fs::Path(items[0]);
    std::vector<asp::fs::Path> paths;
    for (const auto& path : items) {
        paths.push_back(path);
    }
    m_paths = paths;

    setPickerActive(false);
}

void SoberManager::onFileCancelled() {
    m_path = std::nullopt;
    m_paths = std::nullopt;

    setPickerActive(false);
}

void SoberManager::setPickerActive(bool active) {
    m_pickerActive = active;

    if (active) {
        queueInMainThread([this] {
            if (!m_pickerActive) return;

            std::string label;
            if (m_pickerMode == file::PickMode::OpenFolder) {
                label = "Select a folder";
            }
            else if (m_pickerMode == file::PickMode::OpenFile){
                if (m_isMultipleFiles) {
                    label = "Select files";
                }
                else {
                    label = "Select a file";
                }
            }
            else if (m_pickerMode == file::PickMode::SaveFile) {
                label = "Save...";
            }

            m_waitingPopup = WaitingPopup::create(label);
            m_waitingPopup->show();
        });
    }
    else {
        if (m_waitingPopup) m_waitingPopup->removeFromParent();
        m_notify.notifyAll();
    }
}

bool SoberManager::isPickerActive() {
    return m_pickerActive;
}

arc::Notified SoberManager::notified() {
    return m_notify.notified();
}

std::optional<asp::fs::Path> SoberManager::getPath() {
    return m_path;
}

std::optional<std::vector<asp::fs::Path>> SoberManager::getPaths() {
    return m_paths;
}

void SoberManager::setConsoleColors() {
    if (m_logAppender) {
        m_logAppender->append(fmt::format("\033]10;#{}\007", cc3bToHexString(sobriety::utils::getSetting<ccColor3B, "console-foreground-color">())));
        m_logAppender->append(fmt::format("\033]11;#{}\007", cc3bToHexString(sobriety::utils::getSetting<ccColor3B, "console-background-color">())));

        m_logAppender->append(fmt::format("\033]4;33;#{}\007", cc3bToHexString(sobriety::utils::getSetting<ccColor3B, "console-log-info-color">())));
        m_logAppender->append(fmt::format("\033]4;229;#{}\007", cc3bToHexString(sobriety::utils::getSetting<ccColor3B, "console-log-warn-color">())));
        m_logAppender->append(fmt::format("\033]4;9;#{}\007", cc3bToHexString(sobriety::utils::getSetting<ccColor3B, "console-log-error-color">())));
        m_logAppender->append(fmt::format("\033]4;243;#{}\007", cc3bToHexString(sobriety::utils::getSetting<ccColor3B, "console-log-debug-color">())));
        m_logAppender->append(fmt::format("\033]4;54;#{}\007", cc3bToHexString(sobriety::utils::getSetting<ccColor3B, "console-log-trace-color">())));
    
        m_logAppender->append("\033[A\033[B"); // forces a refresh
    }
}

void SoberManager::append(ZStringView value) {
    if (m_logAppender) {
        m_logAppender->append(value);
    }
}

void SoberManager::startLogger() {
    if (!sobriety::utils::getSetting<bool, "show-platform-console", "geode.loader">()) return;

    createTempDir();
    startColorListeners();
    FreeConsole();
    
    auto logPath = fmt::format("/tmp/{}/console.ansi", Mod::get()->getID());
    
    m_logAppender = std::make_shared<FileAppender>(logPath);

    log::LogEvent().listen([this] (log::BorrowedLog const& log) {
        if (log.m_mod) {
            if (!log.m_mod->isLoggingEnabled()) return;
            if (log.m_severity < log.m_mod->getLogLevel()) return;
        }
        
        if (log.m_severity < sobriety::utils::severityFromString(sobriety::utils::getSetting<std::string, "console-log-level", "geode.loader">())) return;

        StringBuffer<> buffer;
        log.formatTo(buffer, sobriety::utils::getSetting<bool, "log-milliseconds", "geode.loader">());

        int color = 0;
        switch (log.m_severity) {
            case Severity::Trace:
                color = 54;
                break;
            case Severity::Debug:
                color = 243;
                break;
            case Severity::Info:
                color = 33;
                break;
            case Severity::Warning:
                color = 229;
                break;
            case Severity::Error:
                color = 9;
                break;
            default:
                color = 7;
                break;
        }

        size_t colorEnd = buffer.view().find_first_of('[') - 1;

        auto str = fmt::format("\033[38;5;{}m{}\033[0m{}\n", color, buffer.view().substr(0, colorEnd), buffer.view().substr(colorEnd));

        if (m_logAppender) m_logAppender->append(str);
    }).leak();
}

void SoberManager::startColorListeners() {
    geode::listenForSettingChanges<ccColor3B>("console-foreground-color", [this] (ccColor3B value) {
        setConsoleColors();
    });
    geode::listenForSettingChanges<ccColor3B>("console-background-color", [this] (ccColor3B value) {
        setConsoleColors();
    });
    geode::listenForSettingChanges<ccColor3B>("console-log-info-color", [this] (ccColor3B value) {
        setConsoleColors();
    });    
    geode::listenForSettingChanges<ccColor3B>("console-log-warn-color", [this] (ccColor3B value) {
        setConsoleColors();
    });
    geode::listenForSettingChanges<ccColor3B>("console-log-error-color", [this] (ccColor3B value) {
        setConsoleColors();
    });
    geode::listenForSettingChanges<ccColor3B>("console-log-debug-color", [this] (ccColor3B value) {
        setConsoleColors();
    });
    geode::listenForSettingChanges<ccColor3B>("console-log-trace-color", [this] (ccColor3B value) {
        setConsoleColors();
    });
}