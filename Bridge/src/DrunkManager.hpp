#pragma once

#include <dbus/dbus.h>
#include <memory>
#include <vector>
#include <mutex>
#include "Utils.hpp"
#include "FilePicker.hpp"
#include "ZStringView.hpp"
#include "FileAppender.hpp"

class DrunkManager : public bridge::utils::Singleton<DrunkManager> {
public:
    void openFilePicker(geode::ZStringView id, geode::ZStringView title, bool multiple, bool isDirectory, geode::ZStringView directory, geode::ZStringView name, geode::ZStringView filters, FilePicker::Type type);
    void removeFilePicker(geode::ZStringView id);

    void browseFiles(geode::ZStringView directory);

    void onFilePicked(geode::ZStringView id, const std::vector<std::string>& paths);
    void onFileCancelled(geode::ZStringView id);

    void openConsole(geode::ZStringView directory, int fontSize, geode::ZStringView foregroundColor, geode::ZStringView backgroundColor, geode::ZStringView logInfoColor, geode::ZStringView logWarnColor, geode::ZStringView logErrorColor, geode::ZStringView logDebugColor, geode::ZStringView logTraceColor);

protected:
    std::mutex m_filePickersMutex;
    geode::utils::StringMap<std::shared_ptr<FilePicker>> m_filePickers;
    std::shared_ptr<FileAppender> m_logAppender;

    bool m_consoleOpen = false;
};