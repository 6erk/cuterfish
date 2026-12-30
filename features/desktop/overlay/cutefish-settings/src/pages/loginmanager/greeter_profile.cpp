// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "pages/loginmanager/greeter_profile.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include "base/file.h"
#include "base/json.h"
#include "cutefish/accounts/user_account.h"

namespace settings {

namespace {

constexpr const char* kGreeterRoot = "/var/lib/cutefish-greeter";

std::string trim(std::string text)
{
    const auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    const auto first = std::find_if_not(text.begin(), text.end(), isSpace);
    const auto last = std::find_if_not(text.rbegin(), text.rend(), isSpace).base();
    if (first >= last)
        return {};
    return std::string(first, last);
}

std::string jsonString(const cutefish::base::json::Value& object, const char* key)
{
    const cutefish::base::json::Value& value = object[key];
    return value.isString() ? value.toString() : std::string();
}

bool jsonBool(const cutefish::base::json::Value& object, const char* key)
{
    const cutefish::base::json::Value& value = object[key];
    return value.isBool() && value.toBool();
}

} // namespace

bool syncGreeterAccount(const cutefish::accounts::UserAccount& account)
{
    const int64_t uid = account.userId() > 0 ? account.userId() : int64_t(getuid());
    struct passwd* pw = getpwuid(uid_t(uid));
    std::string user = account.userName();
    if (user.empty() && pw && pw->pw_name)
        user = pw->pw_name;
    if (user.empty())
        return false;

    // No login screen on this machine: nothing to keep in step.
    std::error_code ec;
    const std::filesystem::path usersRoot = std::filesystem::path(kGreeterRoot) / "users";
    if (!std::filesystem::is_directory(usersRoot, ec) || ec)
        return false;
    const std::filesystem::path dir = usersRoot / user;
    const std::filesystem::path profilePath = dir / "profile.json";

    std::string name = trim(account.displayName());
    if (name.empty() && pw && pw->pw_gecos) {
        std::string gecos = pw->pw_gecos;
        const size_t comma = gecos.find(',');
        if (comma != std::string::npos)
            gecos.erase(comma);
        name = trim(std::move(gecos));
    }
    if (name.empty())
        name = user;

    std::string avatar;
    const std::string icon = account.iconFileName();
    ec.clear();
    if (!icon.empty() && std::filesystem::exists(icon, ec) && !ec && std::filesystem::is_regular_file(icon, ec)
        && !ec) {
        const std::filesystem::path source(icon);
        const std::filesystem::path target = dir / "avatar";
        bool copied = false;
        ec.clear();
        if (std::filesystem::exists(target, ec) && !ec
            && std::filesystem::equivalent(source, target, ec) && !ec) {
            copied = true;
        } else {
            ec.clear();
            std::filesystem::create_directories(dir, ec);
            if (!ec) {
                std::filesystem::copy_file(source, target, std::filesystem::copy_options::overwrite_existing, ec);
                if (!ec) {
                    ::chmod(target.c_str(), 0644);
                    copied = true;
                }
            }
        }
        if (copied)
            avatar = target.string();
    }

    cutefish::base::json::Value root = cutefish::base::json::Value::object();
    if (const std::optional<std::string> text = cutefish::base::file::read(profilePath.string())) {
        const std::optional<cutefish::base::json::Value> parsed = cutefish::base::json::Value::parse(*text);
        if (parsed && parsed->isObject())
            root = *parsed;
    }
    const bool avatarNone = avatar.empty();
    ec.clear();
    const bool exists = std::filesystem::exists(profilePath, ec) && !ec;
    if (exists && jsonString(root, "name") == name && jsonString(root, "avatar") == avatar
        && jsonBool(root, "avatarNone") == avatarNone)
        return true;

    root.insert("name", name);
    root.insert("avatar", avatar);
    root.insert("avatarNone", avatarNone);
    ec.clear();
    std::filesystem::create_directories(dir, ec);
    if (ec)
        return false;
    if (!cutefish::base::file::writeAtomically(profilePath.string(), root.serialize(true) + "\n"))
        return false;
    ::chmod(profilePath.c_str(), 0644);
    return true;
}

} // namespace settings
