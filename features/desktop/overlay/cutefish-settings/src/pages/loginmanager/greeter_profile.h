// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

namespace cutefish::accounts {
class UserAccount;
}

namespace settings {

// Copies the account's name and picture into the login screen's profile for
// its user, keeping the login screen's other settings (wallpaper, clock and
// the rest). The picture is copied into the login screen's user folder; an
// account with no picture gets an empty avatar, so the login screen shows the
// first letter of the name. Returns false when the login screen has no user
// folder or it cannot be written.
bool syncGreeterAccount(const cutefish::accounts::UserAccount& account);

} // namespace settings
