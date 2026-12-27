// Cutefish Apple Glass - classic Apple-inspired SDDM login screen.
// A soft dusk landscape, a large glassy clock, one focused user tile and a
// glass password field; all effects are native QML, no graphical-effects
// modules or external images are needed.
import QtQuick 2.15
import "components"

Rectangle {
    id: root

    width: 1504
    height: 1003
    color: "#0b1529"
    focus: true

    // Theme config (theme.conf), with friendly defaults.
    readonly property string clockFormat: (typeof config !== "undefined" && config.clockFormat) ? String(config.clockFormat) : "hh:mm"
    readonly property bool showClock: !(typeof config !== "undefined" && String(config.showClock) === "false")
    readonly property bool allowUserChange: !(typeof config !== "undefined" && String(config.allowUserChange) === "false")

    // Selected user state, filled from SDDM's userModel.
    property string initialUser: (typeof userModel !== "undefined" && userModel && userModel.lastUser) ? String(userModel.lastUser) : ""
    property var userDirectory: []
    property int selectedIndex: 0
    property string selectedUser: ""
    property string selectedRealName: ""
    property string selectedIcon: ""
    property bool selectedNeedsPassword: true
    property bool usersReady: false

    // Sessions and keyboard.
    property var sessionNames: []
    property int sessionIndex: 0
    property string sessionName: "Default session"
    readonly property var layoutList: (typeof keyboard !== "undefined" && keyboard && keyboard.layouts) ? keyboard.layouts : []
    readonly property string currentLayoutName: (typeof keyboard !== "undefined" && keyboard && keyboard.currentLayout) ? String(keyboard.currentLayout) : ""
    readonly property string currentLayoutLabel: currentLayoutName.length > 0 ? currentLayoutName.toUpperCase() : "US"
    readonly property int expectedUsers: (typeof userModel !== "undefined" && userModel && typeof userModel.count !== "undefined") ? userModel.count : 0
    readonly property int expectedSessions: (typeof sessionModel !== "undefined" && sessionModel && typeof sessionModel.count !== "undefined") ? sessionModel.count : 0

    // Login feedback.
    property bool busy: false
    property bool loginError: false
    property bool fadeOut: false
    property string errorText: ""
    property string noticeText: ""
    property real shakeX: 0
    readonly property bool capsOn: (typeof keyboard !== "undefined" && keyboard && keyboard.capsLock === true)

    readonly property bool forcePowerButtons: (typeof config !== "undefined" && String(config.forcePowerButtons) === "true")
    readonly property bool canSuspend: forcePowerButtons || ((typeof sddm !== "undefined" && sddm) ? sddm.canSuspend === true : false)
    readonly property bool canReboot: forcePowerButtons || ((typeof sddm !== "undefined" && sddm) ? sddm.canReboot !== false : true)
    readonly property bool canPowerOff: forcePowerButtons || ((typeof sddm !== "undefined" && sddm) ? sddm.canPowerOff !== false : true)
    readonly property int userCount: userDirectory.length

    function prettyName(rawName) {
        if (!rawName || rawName.length === 0)
            return "Welcome";
        var cleaned = String(rawName).replace(/[._-]+/g, " ").replace(/\s+/g, " ").trim();
        if (cleaned.length === 0)
            return "Welcome";
        return cleaned.charAt(0).toUpperCase() + cleaned.slice(1);
    }

    function focusPassword() {
        if (passwordInput && !root.busy)
            passwordInput.forceActiveFocus();
    }

    function showError(message) {
        root.loginError = true;
        root.errorText = message;
        root.noticeText = "";
        shakeAnimation.restart();
    }

    function clearError() {
        if (root.loginError || root.noticeText.length > 0) {
            root.loginError = false;
            root.errorText = "";
            root.noticeText = "";
        }
    }

    function applyUser(index) {
        var count = root.userDirectory.length;
        if (count === 0) {
            root.selectedIndex = 0;
            root.selectedUser = root.initialUser.length > 0 ? root.initialUser : "root";
            root.selectedRealName = root.initialUser.length > 0 ? root.prettyName(root.initialUser) : "Welcome";
            root.selectedIcon = "";
            root.selectedNeedsPassword = true;
            return;
        }
        var i = ((index % count) + count) % count;
        var entry = root.userDirectory[i] || {};
        root.selectedIndex = i;
        root.selectedUser = entry.name && entry.name.length > 0 ? entry.name : root.initialUser;
        root.selectedRealName = (entry.realName && entry.realName.length > 0) ? entry.realName : root.prettyName(root.selectedUser);
        root.selectedIcon = entry.icon ? entry.icon : "";
        root.selectedNeedsPassword = entry.needsPassword !== false;
    }

    function updateUsers() {
        var count = root.userDirectory.length;
        if (count === 0) {
            if (!root.usersReady)
                root.applyUser(0);
            return;
        }
        if (!root.usersReady) {
            // Wait until every delegate has reported, so lastIndex maps to the
            // right account even when there are several users.
            if (count < root.expectedUsers)
                return;
            var target = 0;
            var lastIndex = (typeof userModel !== "undefined" && userModel && typeof userModel.lastIndex !== "undefined") ? userModel.lastIndex : -1;
            if (lastIndex >= 0 && lastIndex < count) {
                target = lastIndex;
            } else if (root.initialUser.length > 0) {
                for (var i = 0; i < count; ++i) {
                    if (root.userDirectory[i] && root.userDirectory[i].name === root.initialUser) {
                        target = i;
                        break;
                    }
                }
            }
            root.usersReady = true;
            root.applyUser(target);
            Qt.callLater(root.focusPassword);
        } else if (root.selectedIndex >= count) {
            root.applyUser(0);
        }
    }

    function stepUser(delta) {
        if (!root.allowUserChange || root.userDirectory.length < 2 || root.busy)
            return;
        root.usersReady = true;
        root.applyUser(root.selectedIndex + delta);
        if (passwordInput)
            passwordInput.text = "";
        clearError();
        root.focusPassword();
    }

    function updateSession() {
        var count = root.sessionNames.length;
        if (count === 0) {
            root.sessionName = "Default session";
            return;
        }
        if (!root.sessionInitialized && count < root.expectedSessions)
            return;
        var target = root.sessionIndex;
        var lastIndex = (typeof sessionModel !== "undefined" && sessionModel && typeof sessionModel.lastIndex !== "undefined") ? sessionModel.lastIndex : 0;
        if (!root.sessionInitialized) {
            target = (lastIndex >= 0 && lastIndex < count) ? lastIndex : 0;
            root.sessionInitialized = true;
        }
        target = Math.max(0, Math.min(count - 1, target));
        root.sessionIndex = target;
        root.sessionName = root.sessionNames[target] && root.sessionNames[target].length > 0 ? root.sessionNames[target] : "Default session";
    }

    property bool sessionInitialized: false

    function cycleSession() {
        if (root.sessionNames.length < 2 || root.busy)
            return;
        root.sessionIndex = (root.sessionIndex + 1) % root.sessionNames.length;
        root.sessionName = root.sessionNames[root.sessionIndex];
        root.noticeText = "Session: " + root.sessionName;
        root.loginError = false;
        root.errorText = "";
        root.focusPassword();
    }

    function cycleLayout() {
        var list = root.layoutList;
        if (!list || list.length < 2 || typeof keyboard === "undefined" || !keyboard || typeof keyboard.setLayout !== "function")
            return;
        var current = root.currentLayoutName;
        var idx = 0;
        for (var i = 0; i < list.length; ++i) {
            if (String(list[i]) === current) {
                idx = i;
                break;
            }
        }
        keyboard.setLayout(String(list[(idx + 1) % list.length]));
    }

    function submit() {
        if (root.busy || root.fadeOut)
            return;
        var pwd = passwordInput ? passwordInput.text : "";
        var user = root.selectedUser && root.selectedUser.length > 0 ? root.selectedUser : root.initialUser;
        if (user.length === 0) {
            root.showError("Select a user first.");
            return;
        }
        if (pwd.length === 0 && root.selectedNeedsPassword) {
            root.showError("Enter your password to continue.");
            root.focusPassword();
            return;
        }
        root.busy = true;
        root.loginError = false;
        root.errorText = "";
        root.noticeText = "Signing in\u2026";
        if (typeof sddm !== "undefined" && sddm && typeof sddm.login === "function")
            sddm.login(user, pwd, root.sessionIndex);
        else
            root.busy = false;
    }

    SequentialAnimation {
        id: shakeAnimation
        NumberAnimation { target: root; property: "shakeX"; to: -9; duration: 42; easing.type: Easing.OutQuad }
        NumberAnimation { target: root; property: "shakeX"; to: 8; duration: 52; easing.type: Easing.InOutQuad }
        NumberAnimation { target: root; property: "shakeX"; to: -5; duration: 50; easing.type: Easing.InOutQuad }
        NumberAnimation { target: root; property: "shakeX"; to: 4; duration: 48; easing.type: Easing.InOutQuad }
        NumberAnimation { target: root; property: "shakeX"; to: 0; duration: 60; easing.type: Easing.OutQuad }
    }

    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.submit();
            event.accepted = true;
        } else if (event.key === Qt.Key_Escape) {
            if (passwordInput && passwordInput.text.length > 0) {
                passwordInput.text = "";
                clearError();
            }
            event.accepted = true;
        }
    }

    Connections {
        target: (typeof sddm !== "undefined") ? sddm : null
        function onLoginFailed() {
            root.busy = false;
            root.noticeText = "";
            if (passwordInput)
                passwordInput.text = "";
            root.showError("Incorrect password. Try again.");
            root.focusPassword();
        }
        function onLoginSucceeded() {
            root.busy = true;
            root.loginError = false;
            root.errorText = "";
            root.noticeText = "";
            root.fadeOut = true;
        }
    }

    Component.onCompleted: {
        if (root.userDirectory.length > 0 && !root.usersReady)
            root.updateUsers();
        else if (root.userDirectory.length === 0)
            root.applyUser(0);
        root.updateSession();
        Qt.callLater(root.focusPassword);
    }

    // ------------------------------------------------------------- wallpaper
    LandscapeBackground {
        anchors.fill: parent
    }

    // Clicks on the landscape return keyboard focus to the password field.
    MouseArea {
        anchors.fill: parent
        enabled: !root.busy
        onClicked: root.focusPassword()
    }

    // Smooth dim while the session starts.
    Rectangle {
        anchors.fill: parent
        color: "#030814"
        opacity: root.fadeOut ? 0.62 : 0.0
        visible: opacity > 0.0
        Behavior on opacity { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
    }

    // ----------------------------------------------------------- hidden model probes
    // Repeaters collect user and session details from SDDM's models without
    // depending on role-name details in the visible interface.
    Repeater {
        model: (typeof userModel !== "undefined") ? userModel : null
        delegate: Item {
            visible: false
            width: 0
            height: 0
            Component.onCompleted: {
                var entry = {
                    name: (typeof model.name !== "undefined" && model.name !== null) ? String(model.name) : "",
                    realName: (typeof model.realName !== "undefined" && model.realName !== null) ? String(model.realName) : "",
                    icon: (typeof model.icon !== "undefined" && model.icon !== null) ? String(model.icon) : "",
                    needsPassword: (typeof model.needsPassword !== "undefined") ? (model.needsPassword !== false) : true
                };
                var copy = root.userDirectory.slice();
                while (copy.length <= index)
                    copy.push({ name: "", realName: "", icon: "", needsPassword: true });
                copy[index] = entry;
                root.userDirectory = copy;
                root.updateUsers();
            }
        }
    }

    Repeater {
        model: (typeof sessionModel !== "undefined") ? sessionModel : null
        delegate: Item {
            visible: false
            width: 0
            height: 0
            Component.onCompleted: {
                var copy = root.sessionNames.slice();
                while (copy.length <= index)
                    copy.push("");
                copy[index] = (typeof model.name !== "undefined" && model.name !== null) ? String(model.name) : ("Session " + (index + 1));
                root.sessionNames = copy;
                root.updateSession();
            }
        }
    }

    // ---------------------------------------------------------------- glass clock
    GlassClock {
        id: clock
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Math.round(Math.max(30, root.height * 0.050))
        width: Math.round(Math.max(390, Math.min(590, root.width * 0.37)))
        height: Math.round(Math.max(146, Math.min(174, root.height * 0.166)))
        clockFormat: root.clockFormat
        showClock: root.showClock
    }

    // --------------------------------------------------------------- login column
    Item {
        id: loginColumn
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: Math.round(root.height * 0.072)
        width: 390
        height: 294
        opacity: root.fadeOut ? 0.0 : 1.0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        // Avatar with switch arrows when more than one account exists.
        Item {
            id: avatarRow
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            height: 96

            GlassButton {
                id: prevUser
                circular: true
                buttonHeight: 34
                width: 34
                height: 34
                icon: "chevronLeft"
                anchors.verticalCenter: parent.verticalCenter
                x: avatarTile.x - 48
                visible: root.userCount > 1 && root.allowUserChange
                onClicked: root.stepUser(-1)
            }

            GlassPanel {
                id: avatarTile
                width: 92
                height: 92
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                cornerRadius: 30
                topAlpha: 0.36
                bottomAlpha: 0.10
                shadow: true
                shadowOpacity: 0.30
                borderWidth: 1.4
                borderAlpha: 0.66

                // Photo face, cropped to a soft square like a contact card.
                Image {
                    id: avatarPhoto
                    anchors.centerIn: parent
                    width: 74
                    height: 74
                    source: root.selectedIcon
                    sourceSize: Qt.size(148, 148)
                    fillMode: Image.PreserveAspectCrop
                    smooth: true
                    cache: false
                    visible: status === Image.Ready
                }

                Rectangle {
                    id: avatarFallback
                    anchors.centerIn: parent
                    width: 74
                    height: 74
                    radius: 23
                    visible: !avatarPhoto.visible
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#7bb7ff" }
                        GradientStop { position: 0.55; color: "#3b84f6" }
                        GradientStop { position: 1.0; color: "#1f55c4" }
                    }
                    Rectangle {
                        x: 10
                        y: 7
                        width: parent.width - 20
                        height: parent.height * 0.36
                        radius: height / 2
                        color: Qt.rgba(1, 1, 1, 0.18)
                    }
                    Text {
                        anchors.centerIn: parent
                        text: root.selectedRealName.length > 0 ? root.selectedRealName.charAt(0).toUpperCase() : "C"
                        color: "#ffffff"
                        font.family: "Inter"
                        font.pixelSize: 32
                        font.weight: Font.DemiBold
                    }
                }
            }

            GlassButton {
                id: nextUser
                circular: true
                buttonHeight: 34
                width: 34
                height: 34
                icon: "chevronRight"
                anchors.verticalCenter: parent.verticalCenter
                x: avatarTile.x + avatarTile.width + 14
                visible: root.userCount > 1 && root.allowUserChange
                onClicked: root.stepUser(1)
            }
        }

        // Display name with a soft shadow over the dawn sky.
        Item {
            y: 104
            width: parent.width
            height: 34

            Text {
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: 1.2
                anchors.verticalCenterOffset: 2.4
                text: root.selectedRealName
                color: Qt.rgba(0, 0, 0, 0.36)
                font.family: "Inter"
                font.pixelSize: 25
                font.weight: Font.DemiBold
                font.letterSpacing: 0.2
            }
            Text {
                anchors.centerIn: parent
                text: root.selectedRealName
                color: "#ffffff"
                font.family: "Inter"
                font.pixelSize: 25
                font.weight: Font.DemiBold
                font.letterSpacing: 0.2
            }
        }

        // Glass password field.
        Item {
            id: passwordWrap
            y: 148
            anchors.horizontalCenter: parent.horizontalCenter
            width: 322
            height: 46
            transform: Translate { x: root.shakeX }

            GlassPanel {
                anchors.fill: parent
                cornerRadius: 23
                topAlpha: passwordInput.activeFocus ? 0.30 : 0.24
                bottomAlpha: 0.09
                shadow: true
                shadowOpacity: 0.22
                borderWidth: passwordInput.activeFocus ? 1.5 : 1.1
                borderAlpha: root.loginError ? 0.72 : (passwordInput.activeFocus ? 0.72 : 0.42)
            }

            Rectangle {
                visible: root.loginError
                anchors.fill: parent
                radius: 23
                color: "transparent"
                border.width: 1.3
                border.color: Qt.rgba(1, 0.55, 0.55, 0.72)
            }

            IconGlyph {
                x: 17
                anchors.verticalCenter: parent.verticalCenter
                width: 16
                height: 16
                name: "lock"
                color: "#ffffff"
                opacityValue: passwordInput.activeFocus ? 0.92 : 0.70
                strokeWidth: 1.7
            }

            Text {
                x: 43
                anchors.verticalCenter: parent.verticalCenter
                visible: passwordInput.text.length === 0
                text: "Enter password"
                color: Qt.rgba(1, 1, 1, 0.66)
                font.family: "Inter"
                font.pixelSize: 14
                font.weight: Font.Normal
                font.letterSpacing: 0.2
            }

            TextInput {
                id: passwordInput
                x: 43
                y: 0
                width: parent.width - 43 - 50
                height: parent.height
                verticalAlignment: TextInput.AlignVCenter
                color: "#ffffff"
                selectionColor: "#8cc0ff"
                selectedTextColor: "#0b1a33"
                font.family: "Inter"
                font.pixelSize: 16
                font.letterSpacing: 1.0
                echoMode: TextInput.Password
                passwordCharacter: "\u25cf"
                passwordMaskDelay: 0
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhHiddenText
                activeFocusOnTab: true
                selectByMouse: true
                clip: true
                enabled: !root.busy
                focus: true
                onTextChanged: {
                    if (root.loginError)
                        root.clearError();
                }
                onAccepted: root.submit()
            }

            GlassButton {
                id: submitButton
                circular: true
                accent: true
                buttonHeight: 34
                width: 34
                height: 34
                icon: "arrowRight"
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                visible: passwordInput.text.length > 0 && !root.busy
                onClicked: root.submit()
            }
        }

        // Error / Caps Lock line; fixed height so nothing jumps when it appears.
        Item {
            y: 202
            width: parent.width
            height: 26

            Row {
                anchors.centerIn: parent
                spacing: 6
                visible: root.errorText.length > 0 || root.capsOn || root.noticeText.length > 0
                opacity: visible ? 1.0 : 0.0
                Behavior on opacity { NumberAnimation { duration: 140 } }

                IconGlyph {
                    visible: root.errorText.length > 0 || root.capsOn
                    anchors.verticalCenter: parent.verticalCenter
                    width: 14
                    height: 14
                    name: root.errorText.length > 0 ? "warning" : "capslock"
                    color: root.errorText.length > 0 ? "#ffd0d0" : "#fff0c4"
                    opacityValue: 0.95
                    strokeWidth: 1.8
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.errorText.length > 0 ? root.errorText
                          : (root.capsOn ? "Caps Lock is on" : root.noticeText)
                    color: root.errorText.length > 0 ? "#ffe3e3" : (root.capsOn ? "#fff2cf" : "rgba(255,255,255,0.85)")
                    font.family: "Inter"
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.35)
                }
            }
        }
    }

    // -------------------------------------------------------------- bottom row
    Row {
        anchors.left: parent.left
        anchors.leftMargin: 30
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 26
        spacing: 9

        GlassButton {
            buttonHeight: 36
            icon: "screen"
            label: root.sessionName
            showChevron: root.sessionNames.length > 1
            enabled: root.sessionNames.length > 1 && !root.busy
            onClicked: root.cycleSession()
        }

        GlassButton {
            visible: root.layoutList.length > 0
            buttonHeight: 36
            icon: "keyboard"
            label: root.currentLayoutLabel
            showChevron: root.layoutList.length > 1
            enabled: root.layoutList.length > 1 && !root.busy
            onClicked: root.cycleLayout()
        }
    }

    // Power actions, centered along the bottom edge like the classic login.
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 26
        spacing: 10

        GlassButton {
            visible: root.canSuspend
            buttonHeight: 38
            icon: "sleep"
            label: "Sleep"
            enabled: !root.busy
            onClicked: if (typeof sddm !== "undefined" && sddm) sddm.suspend()
        }

        GlassButton {
            visible: root.canReboot
            buttonHeight: 38
            icon: "restart"
            label: "Restart"
            enabled: !root.busy
            onClicked: if (typeof sddm !== "undefined" && sddm) sddm.reboot()
        }

        GlassButton {
            visible: root.canPowerOff
            buttonHeight: 38
            icon: "power"
            label: "Shut Down"
            enabled: !root.busy
            onClicked: if (typeof sddm !== "undefined" && sddm) sddm.powerOff()
        }
    }

    // Small host mark on the bottom right keeps the corner balanced.
    Text {
        anchors.right: parent.right
        anchors.rightMargin: 32
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 36
        text: (typeof sddm !== "undefined" && sddm && sddm.hostName) ? String(sddm.hostName) : ""
        color: Qt.rgba(1, 1, 1, 0.34)
        font.family: "Inter"
        font.pixelSize: 12
        font.weight: Font.Medium
        font.letterSpacing: 0.8
    }
}
