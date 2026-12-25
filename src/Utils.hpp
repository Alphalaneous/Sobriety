#pragma once

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace sobriety::utils {

    inline geode::Severity severityFromString(ZStringView severity) {
        if (severity == "trace") return geode::Severity::Trace;
        if (severity == "debug") return geode::Severity::Debug;
        if (severity == "info") return geode::Severity::Info;
        if (severity == "warning") return geode::Severity::Warning;
        if (severity == "error") return geode::Severity::Error;
        return geode::Severity::Info;
    }

    template<class S, geode::utils::string::ConstexprString Key, geode::utils::string::ConstexprString ModID = "alphalaneous.sobriety">
    const S& getSetting() {
        static auto mod = geode::Loader::get()->getLoadedMod(ModID.data());
        static auto setting = mod->template getSettingValue<S>(Key.data());
        static auto listener = geode::listenForSettingChanges<S>(Key.data(), [] (S value) {
            setting = std::move(value);
        });
        return setting;
    }
}