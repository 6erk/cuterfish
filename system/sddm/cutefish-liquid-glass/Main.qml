// Cutefish Liquid Glass - iOS 26 style SDDM lock screen.
// A huge translucent glass clock and one liquid glass slide-to-unlock control
// sit over a blurred green forest wallpaper. Corner tools are plain text and
// icons without glass plates. All effects are native QML.
import QtQuick 2.15
import "components"

Rectangle {
    id: root

    width: 1504
    height: 1003
    color: "#07140f"
    focus: true

    // Theme config (theme.conf), with friendly defaults.
    readonly property string clockFormat: (typeof config !== "undefined" && config.clockFormat) ? String(config.clockFormat) : "hh:mm"
    readonly property bool showClock: !(typeof config !== "undefined" && String(config.showClock) === "false")
    readonly property bool allowUserChange: !(typeof config !== "undefined" && String(config.allowUserChange) === "false")
    readonly property string backgroundSource: (typeof config !== "undefined" && config.backgroundImage) ? String(config.backgroundImage) : "background.png"
    readonly property bool forcePowerButtons: (typeof config !== "undefined" && String(config.forcePowerButtons) === "true")

    // Selected user state, filled from SDDM's userModel.
    property string initialUser: (typeof userModel !== "undefined" && userModel && userModel.lastUser) ? String(userModel.lastUser) : ""
    property var userDirectory: []
    property int selectedIndex: 0
    property string selectedUser: ""
    property string selectedRealName: ""
    property bool selectedNeedsPassword: true
    property bool usersReady: false

    // Sessions and keyboard.
    property var sessionNames: []
    property int sessionIndex: 0
    property string sessionName: "Default session"
    property bool sessionInitialized: false
    readonly property var layoutList: (typeof keyboard !== "undefined" && keyboard && keyboard.layouts) ? keyboard.layouts : []
    readonly property string currentLayoutName: (typeof keyboard !== "undefined" && keyboard && keyboard.currentLayout) ? String(keyboard.currentLayout) : ""
    readonly property string currentLayoutLabel: currentLayoutName.length > 0 ? currentLayoutName.toUpperCase() : "US"
    readonly property int expectedUsers: (typeof userModel !== "undefined" && userModel && typeof userModel.count !== "undefined") ? userModel.count : 0
    readonly property int expectedSessions: (typeof sessionModel !== "undefined" && sessionModel && typeof sessionModel.count !== "undefined") ? sessionModel.count : 0

    // Screen state: "lock" shows only the big clock and the slider;
    // "signin" adds the password field after the first slide.
    property string stage: "lock"

    // Login feedback.
    property bool busy: false
    property bool loginError: false
    property bool fadeOut: false
    property string errorText: ""
    property string noticeText: ""
    property real shakeX: 0
    readonly property bool capsOn: (typeof keyboard !== "undefined" && keyboard && keyboard.capsLock === true)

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
        if (root.stage === "signin" && passwordInput && !root.busy)
            passwordInput.forceActiveFocus();
    }

    function focusScreen() {
        if (root.stage === "signin")
            root.focusPassword();
        else
            root.forceActiveFocus();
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
            root.selectedNeedsPassword = true;
            return;
        }
        var i = ((index % count) + count) % count;
        var entry = root.userDirectory[i] || {};
        root.selectedIndex = i;
        root.selectedUser = entry.name && entry.name.length > 0 ? entry.name : root.initialUser;
        root.selectedRealName = (entry.realName && entry.realName.length > 0) ? entry.realName : root.prettyName(root.selectedUser);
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
            Qt.callLater(root.focusScreen);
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
        root.clearError();
        root.focusScreen();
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

    function cycleSession() {
        if (root.sessionNames.length < 2 || root.busy)
            return;
        root.sessionIndex = (root.sessionIndex + 1) % root.sessionNames.length;
        root.sessionName = root.sessionNames[root.sessionIndex];
        root.noticeText = "Session: " + root.sessionName;
        root.loginError = false;
        root.errorText = "";
        root.focusScreen();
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

    function enterSignin() {
        if (root.busy || root.fadeOut)
            return;
        if (!root.selectedNeedsPassword) {
            root.submit();
            return;
        }
        root.stage = "signin";
        root.clearError();
        slider.reset();
        Qt.callLater(root.focusPassword);
    }

    function backToLock() {
        if (root.busy || root.fadeOut)
            return;
        if (root.stage === "signin") {
            root.stage = "lock";
            if (passwordInput)
                passwordInput.text = "";
            root.clearError();
            slider.reset();
        }
        root.forceActiveFocus();
    }

    function submit() {
        if (root.busy || root.fadeOut)
            return;
        var pwd = passwordInput ? passwordInput.text : "";
        var user = root.selectedUser && root.selectedUser.length > 0 ? root.selectedUser : root.initialUser;
        if (user.length === 0) {
            root.showError("Select a user first.");
            slider.reset();
            return;
        }
        if (pwd.length === 0 && root.selectedNeedsPassword) {
            root.showError("Enter your password to continue.");
            root.focusPassword();
            slider.reset();
            return;
        }
        root.busy = true;
        root.loginError = false;
        root.errorText = "";
        root.noticeText = "Signing in\u2026";
        if (typeof sddm !== "undefined" && sddm && typeof sddm.login === "function") {
            sddm.login(user, pwd, root.sessionIndex);
        } else {
            root.busy = false;
            root.noticeText = "";
            slider.reset();
        }
    }

    function handleSlider() {
        if (root.busy || root.fadeOut) {
            slider.reset();
            return;
        }
        if (root.stage === "lock")
            root.enterSignin();
        else
            root.submit();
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
            if (root.stage === "lock")
                root.enterSignin();
            else
                root.submit();
            event.accepted = true;
        } else if (event.key === Qt.Key_Escape) {
            if (root.stage === "signin") {
                if (passwordInput && passwordInput.text.length > 0) {
                    passwordInput.text = "";
                    root.clearError();
                } else {
                    root.backToLock();
                }
            } else {
                root.clearError();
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
            slider.reset();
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
        Qt.callLater(root.focusScreen);
    }

    // ------------------------------------------------------------- wallpaper
    // Fallback green gradient in case the background image is missing.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.00; color: "#0d2a20" }
            GradientStop { position: 0.50; color: "#164436" }
            GradientStop { position: 1.00; color: "#071a12" }
        }
    }

    Image {
        id: backgroundImage
        anchors.fill: parent
        source: root.backgroundSource
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        smooth: true
        cache: true
        visible: status === Image.Ready
    }

    // Soft darkening at the top and bottom keeps white text readable.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.00; color: Qt.rgba(0.02, 0.07, 0.05, 0.52) }
            GradientStop { position: 0.30; color: Qt.rgba(0.02, 0.07, 0.05, 0.08) }
            GradientStop { position: 0.68; color: Qt.rgba(0.02, 0.06, 0.04, 0.10) }
            GradientStop { position: 1.00; color: Qt.rgba(0.01, 0.05, 0.03, 0.62) }
        }
    }

    // Clicks on the wallpaper return keyboard focus to the right field.
    MouseArea {
        anchors.fill: parent
        enabled: !root.busy
        onClicked: root.focusScreen()
    }

    // Smooth dim while the session starts.
    Rectangle {
        anchors.fill: parent
        color: "#030f0b"
        opacity: root.fadeOut ? 0.62 : 0.0
        visible: opacity > 0.0
        Behavior on opacity { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
    }

    // ----------------------------------------------------------- hidden model probes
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
                    needsPassword: (typeof model.needsPassword !== "undefined") ? (model.needsPassword !== false) : true
                };
                var copy = root.userDirectory.slice();
                while (copy.length <= index)
                    copy.push({ name: "", realName: "", needsPassword: true });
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
    LiquidClock {
        id: clock
        x: Math.round((root.width - width) / 2)
        y: root.stage === "lock" ? Math.round(root.height * 0.115) : Math.round(root.height * 0.075)
        width: root.stage === "lock"
               ? Math.round(Math.max(460, Math.min(root.width * 0.88, 1300)))
               : Math.round(Math.max(280, Math.min(root.width * 0.40, 560)))
        clockFormat: root.clockFormat
        showClock: root.showClock

        Behavior on y { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
        Behavior on width { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
    }

    // ------------------------------------------------------------- identity row
    Item {
        id: identity
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.stage === "lock"
           ? Math.round(clock.y + clock.height + root.height * 0.035)
           : Math.round(clock.y + clock.height + root.height * 0.045)
        width: identityRow.width
        height: identityRow.height

        Behavior on y { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }

        Row {
            id: identityRow
            spacing: 14

            PlainButton {
                visible: root.userCount > 1 && root.allowUserChange
                icon: "chevronLeft"
                iconSize: 18
                enabled: !root.busy
                anchors.verticalCenter: parent.verticalCenter
                onClicked: root.stepUser(-1)
            }

            // Avatar: a small glass bead with the user's initial.
            Item {
                width: 46
                height: 46
                anchors.verticalCenter: parent.verticalCenter

                Rectangle {
                    anchors.fill: parent
                    anchors.topMargin: 4
                    radius: width / 2
                    color: "#000000"
                    opacity: 0.32
                }
                Rectangle {
                    id: avatarBead
                    anchors.fill: parent
                    radius: width / 2
                    border.width: 1.3
                    border.color: Qt.rgba(1, 1, 1, 0.66)
                    gradient: Gradient {
                        GradientStop { position: 0.00; color: Qt.rgba(0.62, 0.86, 0.98, 0.82) }
                        GradientStop { position: 0.52; color: Qt.rgba(0.22, 0.52, 0.86, 0.78) }
                        GradientStop { position: 1.00; color: Qt.rgba(0.10, 0.32, 0.62, 0.86) }
                    }
                }
                // Top sheen of the bead.
                Rectangle {
                    x: parent.width * 0.20
                    y: parent.height * 0.08
                    width: parent.width * 0.60
                    height: parent.height * 0.34
                    radius: height / 2
                    color: Qt.rgba(1, 1, 1, 0.30)
                }
                Text {
                    anchors.centerIn: parent
                    text: root.selectedRealName.length > 0 ? root.selectedRealName.charAt(0).toUpperCase() : "C"
                    color: "#ffffff"
                    font.family: "Inter"
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.30)
                }
            }

            Item {
                width: nameLabel.width
                height: nameLabel.height
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: 1
                    anchors.verticalCenterOffset: 2
                    text: root.selectedRealName
                    color: Qt.rgba(0, 0, 0, 0.45)
                    font.family: "Inter"
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.2
                }
                Text {
                    id: nameLabel
                    anchors.centerIn: parent
                    text: root.selectedRealName
                    color: Qt.rgba(1, 1, 1, 0.96)
                    font.family: "Inter"
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.2
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.35)
                }
            }

            PlainButton {
                visible: root.userCount > 1 && root.allowUserChange
                icon: "chevronRight"
                iconSize: 18
                enabled: !root.busy
                anchors.verticalCenter: parent.verticalCenter
                onClicked: root.stepUser(1)
            }
        }
    }

    // ------------------------------------------------------------- password field
    Item {
        id: passwordWrap
        visible: root.stage === "signin"
        opacity: visible ? 1.0 : 0.0
        anchors.horizontalCenter: parent.horizontalCenter
        y: identity.y + identity.height + Math.round(root.height * 0.030)
        width: Math.round(Math.max(300, Math.min(380, root.width * 0.28)))
        height: 54
        transform: Translate { x: root.shakeX }

        Behavior on opacity { NumberAnimation { duration: 200 } }
        Behavior on y { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }

        // Shadow under the field.
        Rectangle {
            anchors.fill: parent
            anchors.topMargin: 6
            radius: height / 2
            color: "#000000"
            opacity: 0.28
        }

        // Slim frosted input capsule (the only glass field on the screen).
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            border.width: passwordInput.activeFocus ? 1.5 : 1.1
            border.color: root.loginError
                          ? Qt.rgba(1.0, 0.58, 0.58, 0.85)
                          : Qt.rgba(1, 1, 1, passwordInput.activeFocus ? 0.62 : 0.34)
            gradient: Gradient {
                GradientStop { position: 0.00; color: Qt.rgba(1, 1, 1, passwordInput.activeFocus ? 0.30 : 0.24) }
                GradientStop { position: 0.50; color: Qt.rgba(1, 1, 1, 0.12) }
                GradientStop { position: 1.00; color: Qt.rgba(1, 1, 1, 0.10) }
            }
        }

        // Inner top sheen.
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1.4
            radius: height / 2
            gradient: Gradient {
                GradientStop { position: 0.00; color: Qt.rgba(1, 1, 1, 0.20) }
                GradientStop { position: 0.42; color: Qt.rgba(1, 1, 1, 0.02) }
                GradientStop { position: 1.00; color: Qt.rgba(1, 1, 1, 0.0) }
            }
        }

        IconGlyph {
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            name: "lock"
            color: "#ffffff"
            opacityValue: passwordInput.activeFocus ? 0.94 : 0.72
            strokeWidth: 1.7
        }

        Text {
            x: 48
            anchors.verticalCenter: parent.verticalCenter
            visible: passwordInput.text.length === 0
            text: "Enter password"
            color: Qt.rgba(1, 1, 1, 0.66)
            font.family: "Inter"
            font.pixelSize: 15
            font.weight: Font.Normal
            font.letterSpacing: 0.2
        }

        TextInput {
            id: passwordInput
            x: 48
            y: 0
            width: parent.width - 48 - 22
            height: parent.height
            verticalAlignment: TextInput.AlignVCenter
            color: "#ffffff"
            selectionColor: "#9fd6c0"
            selectedTextColor: "#08201a"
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
            onTextChanged: {
                if (root.loginError)
                    root.clearError();
            }
            onAccepted: root.submit()
        }
    }

    // Error / Caps Lock / notice line under the password field.
    Item {
        id: messageRow
        visible: root.stage === "signin"
        anchors.horizontalCenter: parent.horizontalCenter
        y: passwordWrap.y + passwordWrap.height + 10
        width: root.width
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
                color: root.errorText.length > 0 ? "#ffd4d4" : "#fff0c4"
                opacityValue: 0.95
                strokeWidth: 1.8
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.errorText.length > 0 ? root.errorText
                      : (root.capsOn ? "Caps Lock is on" : root.noticeText)
                color: root.errorText.length > 0 ? "#ffe6e6" : (root.capsOn ? "#fff2cf" : "rgba(255,255,255,0.88)")
                font.family: "Inter"
                font.pixelSize: 13
                font.weight: Font.Medium
                style: Text.Raised
                styleColor: Qt.rgba(0, 0, 0, 0.42)
            }
        }
    }

    // Small plain "Lock" link at the top left while entering a password.
    PlainButton {
        visible: root.stage === "signin"
        anchors.left: parent.left
        anchors.leftMargin: 22
        anchors.top: parent.top
        anchors.topMargin: 18
        icon: "chevronLeft"
        label: "Lock"
        enabled: !root.busy
        onClicked: root.backToLock()
    }

    // ------------------------------------------------------------- liquid slider
    LiquidSlider {
        id: slider
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.round(Math.max(42, root.height * 0.055))
        width: Math.round(Math.max(330, Math.min(440, root.width * 0.31)))
        height: Math.round(Math.max(52, Math.min(60, root.height * 0.060)))
        label: root.stage === "lock" ? "Slide to unlock" : "Slide to sign in"
        busyLabel: "Signing in\u2026"
        busy: root.busy
        interactive: !root.busy && !root.fadeOut
        onCompleted: root.handleSlider()
    }

    // ----------------------------------------------------- quiet corner controls
    Row {
        anchors.left: parent.left
        anchors.leftMargin: 24
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 22
        spacing: 8

        PlainButton {
            icon: "screen"
            label: root.sessionName
            showChevron: root.sessionNames.length > 1
            enabled: root.sessionNames.length > 1 && !root.busy
            onClicked: root.cycleSession()
        }

        PlainButton {
            visible: root.layoutList.length > 0
            icon: "keyboard"
            label: root.currentLayoutLabel
            showChevron: root.layoutList.length > 1
            enabled: root.layoutList.length > 1 && !root.busy
            onClicked: root.cycleLayout()
        }
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 18
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 22
        spacing: 2

        PlainButton {
            visible: root.canSuspend
            icon: "sleep"
            iconSize: 19
            enabled: !root.busy
            onClicked: if (typeof sddm !== "undefined" && sddm) sddm.suspend()
        }

        PlainButton {
            visible: root.canReboot
            icon: "restart"
            iconSize: 19
            enabled: !root.busy
            onClicked: if (typeof sddm !== "undefined" && sddm) sddm.reboot()
        }

        PlainButton {
            visible: root.canPowerOff
            icon: "power"
            iconSize: 19
            enabled: !root.busy
            onClicked: if (typeof sddm !== "undefined" && sddm) sddm.powerOff()
        }
    }
}
