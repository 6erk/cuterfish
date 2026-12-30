// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_AUTH_GREETER_PROFILE_H
#define CUTEFISH_AUTH_GREETER_PROFILE_H

#include <optional>
#include <string>

#include "base/file.h"
#include "base/json.h"

namespace cutefish::auth {

// The login screen profile of a user, as the Login Manager page in Settings
// reads and writes it: name, picture, wallpaper, 24-hour clock,
// language and the clock font, weight, material, intensity, tint and date.
struct GreeterProfile
{
    bool valid = false;
    std::string name;
    std::string avatar;
    std::string wallpaper;
    bool use24h = true;
    std::string language = "auto";
    std::string font = "rounded";
    int weight = 680;
    std::string material = "glass";
    double intensity = 0.6;
    std::string tint = "#FFFFFF";
    std::string date = "long";
};

inline std::string greeterProfilePath(const std::string &user)
{
    return "/var/lib/cutefish-greeter/users/" + user + "/profile.json";
}

// An invalid profile when the user has none (or it cannot be read): the caller
// then keeps the plain lock screen.
inline GreeterProfile readGreeterProfile(const std::string &user)
{
    GreeterProfile profile;
    if (user.empty() || user == "." || user == ".." || user.find('/') != std::string::npos)
        return profile;
    std::optional<std::string> text = base::file::read(greeterProfilePath(user));
    if (!text) {
        // Profiles saved by the older MacShell login screen stay readable.
        const std::string legacy = "/var/lib/macshell-greeter/users/" + user + "/profile.json";
        if (legacy != greeterProfilePath(user))
            text = base::file::read(legacy);
    }
    if (!text)
        return profile;
    const std::optional<base::json::Value> parsed = base::json::Value::parse(*text);
    if (!parsed || !parsed->isObject())
        return profile;
    const base::json::Value &root = *parsed;
    const auto string = [](const base::json::Value &object, const char *key,
                           const std::string &fallback) {
        const base::json::Value &value = object[key];
        return value.isString() ? value.toString() : fallback;
    };
    profile.name = string(root, "name", {});
    profile.avatar = string(root, "avatar", {});
    profile.wallpaper = string(root, "wallpaper", {});
    profile.use24h = root["use24h"].isBool() ? root["use24h"].toBool() : true;
    profile.language = string(root, "language", "auto");
    const base::json::Value &clock = root["clock"];
    if (clock.isObject()) {
        profile.font = string(clock, "f", profile.font);
        profile.material = string(clock, "m", profile.material);
        profile.tint = string(clock, "c", profile.tint);
        profile.date = string(clock, "d", profile.date);
        if (clock["w"].isNumber())
            profile.weight = int(clock["w"].toInt(profile.weight));
        if (clock["i"].isNumber())
            profile.intensity = clock["i"].toDouble(profile.intensity);
    }
    profile.valid = true;
    return profile;
}

} // namespace cutefish::auth

#endif // CUTEFISH_AUTH_GREETER_PROFILE_H
