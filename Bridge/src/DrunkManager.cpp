#include "DrunkManager.hpp"
#include <matjson.hpp>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/prctl.h>
#include <fmt/format.h>
#include <sys/wait.h>
#include "Client.hpp"

void DrunkManager::openFilePicker(geode::ZStringView id, geode::ZStringView title, bool multiple, bool isDirectory, geode::ZStringView directory, geode::ZStringView name, geode::ZStringView filters, FilePicker::Type type) {
    std::shared_ptr<FilePicker> picker;

    {
        std::lock_guard<std::mutex> lock(m_filePickersMutex);
        if (m_filePickers.contains(id)) return;

        picker = std::make_shared<FilePicker>(id, title, multiple, isDirectory, directory, name, filters, type);
        m_filePickers[id] = picker;
    }

    picker->openFilePicker();
}

void DrunkManager::removeFilePicker(geode::ZStringView id) {
    std::lock_guard<std::mutex> lock(m_filePickersMutex);

    m_filePickers.erase(id);
}

// opens faster than system("xdg-open...") by like 1 second
void DrunkManager::browseFiles(geode::ZStringView directory) {
    pid_t pid = fork();

    if (pid == 0) {
        std::vector<char*> args;
        args.push_back(const_cast<char*>("xdg-open"));
        args.push_back(const_cast<char*>(directory.c_str()));
        args.push_back(nullptr);

        execvp("xdg-open", args.data());

        _exit(1);
    }
}

void DrunkManager::onFilePicked(geode::ZStringView id, const std::vector<std::string>& paths) {
    matjson::Value json;
    json["type"] = "file_picker";
    json["status"] = "picked";
    json["id"] = id;
    
    auto vec = std::vector<matjson::Value>();

    for (const auto& path : paths) {
        vec.push_back(path);
    }

    json["items"] = vec;

    Client::get()->sendMessage(json.dump());
}

void DrunkManager::onFileCancelled(geode::ZStringView id) {
    matjson::Value json;
    json["type"] = "file_picker";
    json["status"] = "cancelled";
    json["id"] = id;

    Client::get()->sendMessage(json.dump());
}

void DrunkManager::openConsole(geode::ZStringView directory, int fontSize, geode::ZStringView foregroundColor, geode::ZStringView backgroundColor, geode::ZStringView logInfoColor, geode::ZStringView logWarnColor, geode::ZStringView logErrorColor, geode::ZStringView logDebugColor, geode::ZStringView logTraceColor) {
    if (m_consoleOpen) return;

    if (system("which xterm > /dev/null 2>&1") != 0) {
        return;
    }

    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return;
    }

    if (pid == 0) {

        prctl(PR_SET_PDEATHSIG, SIGTERM);

        if (getppid() == 1) {
            _exit(1);
        }

        std::string fontSizeStr = std::to_string(fontSize);

        execlp(
            "xterm",
            "xterm",
            "-fa", "Monospace",
            "-T", "Geometry Dash",
            "-fs", fontSizeStr.c_str(),
            "-xrm", "XTerm*VT100.Translations: #override Ctrl Shift <Key>C: copy-selection(CLIPBOARD)",
            "-e", "tail", "-F", directory.c_str(),
            (char*)nullptr
        );

        perror("execlp");
        _exit(1);
    }

    m_logAppender = std::make_shared<FileAppender>(directory.c_str());

    m_logAppender->append(fmt::format("\033]10;#{}\007", foregroundColor));
    m_logAppender->append(fmt::format("\033]11;#{}\007", backgroundColor));

    m_logAppender->append(fmt::format("\033]4;33;#{}\007", logInfoColor));
    m_logAppender->append(fmt::format("\033]4;229;#{}\007", logWarnColor));
    m_logAppender->append(fmt::format("\033]4;9;#{}\007", logErrorColor));
    m_logAppender->append(fmt::format("\033]4;243;#{}\007", logDebugColor));
    m_logAppender->append(fmt::format("\033]4;54;#{}\007", logTraceColor));

    m_logAppender->append("\033[A\033[B"); // forces a refresh

    m_consoleOpen = true;

    std::thread([this, pid]() {
        int status = 0;

        if (waitpid(pid, &status, 0) == pid) {
            matjson::Value json;
            json["type"] = "close";
            Client::get()->sendMessage(json.dump());
        }
    }).detach();
}