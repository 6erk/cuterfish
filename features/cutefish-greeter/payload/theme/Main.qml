// Cutefish login screen — MacShell greeter style for SDDM (Qt 6 / QtQuick).
//
// The whole look lives inside this QML scene: the wallpaper, the vignette, the
// blurred backdrop and the Liquid Glass slabs (the same glass shaders as
// MacShell) are all rendered here, so the glass is really translucent over the
// wallpaper and needs no compositor behind the greeter.
//
// Settings come from /var/lib/cutefish-greeter (the Login Manager page in
// Cutefish Settings); cutefish-greeter-sync bundles them into config.js when
// the login screen starts.
import QtQuick
import QtQuick.Effects
import "I18n.js" as I18n
import "config.js" as Config

Item {
    id: root
    width: Screen.width
    height: Screen.height
    focus: true

    property real u: Math.max(0.6, height / 1200)
    readonly property string fam: "Open Runde"
    readonly property var bundle: (typeof Config !== "undefined" && Config && Config.GREETER) ? Config.GREETER : ({})
    readonly property var status: (bundle.status && typeof bundle.status === "object") ? bundle.status : ({})

    FontLoader { source: Qt.resolvedUrl("fonts/OpenRunde-Regular.otf") }
    FontLoader { source: Qt.resolvedUrl("fonts/OpenRunde-Semibold.otf") }

    // ── accounts and sessions ──
    property var users: []            // merged SDDM users + greeter profiles
    property var sddmUsers: []
    property var sddmSessions: []
    property int userIdx: 0
    property int sessionIdx: 0
    property var cu: users.length > 0 ? users[Math.min(userIdx, users.length - 1)] : null
    readonly property string loginUser: cu ? cu.user : ""
    readonly property string userName: cu ? (cu.name || cu.user) : ""
    readonly property string wallpaperFile: cu && cu.wallpaper ? String(cu.wallpaper) : ""
    readonly property bool use24h: !(cu && cu.use24h === false)
    readonly property bool needsPassword: !(cu && cu.needsPassword === false)
    readonly property string language: cu && cu.language ? String(cu.language) : "auto"
    property var layouts: (typeof keyboard !== "undefined" && keyboard && keyboard.layouts) ? keyboard.layouts : []
    readonly property string layoutLabel: {
        if (typeof keyboard === "undefined" || !keyboard || !keyboard.currentLayout)
            return "";
        return String(keyboard.currentLayout).toUpperCase();
    }
    property bool capsLock: (typeof keyboard !== "undefined" && keyboard) ? keyboard.capsLock === true : false

    // ── login state ──
    property string pass: ""
    property bool busy: false
    property int fails: 0
    property string message: ""
    property bool engaged: false
    property bool unlocking: false
    property bool shown: false
    property bool enterHeld: false
    property date now: new Date()

    readonly property int expectedUsers: (typeof userModel !== "undefined" && userModel) ? userModel.count : 0
    readonly property int expectedSessions: (typeof sessionModel !== "undefined" && sessionModel) ? sessionModel.count : 0
    property bool usersBuilt: false
    property bool sessionsBuilt: false

    function findProfile(user) {
        var list = (bundle.users && bundle.users.length !== undefined) ? bundle.users : [];
        for (var i = 0; i < list.length; i++)
            if (list[i] && list[i].user === user)
                return list[i];
        return null;
    }

    function fileUrl(path) {
        if (!path)
            return "";
        path = String(path);
        if (path.indexOf("file:") === 0)
            return path;
        return "file://" + path;
    }

    function mergeUser(su) {
        var p = findProfile(su.user);
        var name = (p && p.name) ? String(p.name) : (su.realName && su.realName.length > 0 ? su.realName : su.user);
        // The picture comes from the Login Manager page (a copy of the account's
        // picture). Without one the login screen shows the name's first letter,
        // like the lock screen, instead of SDDM's generic silhouette.
        var avatar = (p && p.avatar) ? fileUrl(p.avatar) : "";
        var wall = (p && p.wallpaper) ? String(p.wallpaper) : "";
        if (wall === "")
            wall = bundle.defaultWallpaper ? String(bundle.defaultWallpaper) : "";
        return {
            user: su.user,
            name: name,
            avatar: avatar,
            wallpaper: wall,
            use24h: (p && p.use24h === false) ? false : true,
            language: (p && p.language) ? String(p.language) : "auto",
            clock: (p && p.clock && typeof p.clock === "object") ? p.clock : ({}),
            needsPassword: su.needsPassword !== false
        };
    }

    function addSddmUser(entry) {
        var list = sddmUsers.slice();
        list.push(entry);
        sddmUsers = list;
        if (sddmUsers.length >= expectedUsers && expectedUsers > 0)
            buildUsers();
    }

    function buildUsers() {
        if (usersBuilt)
            return;
        usersBuilt = true;
        var out = [];
        for (var i = 0; i < sddmUsers.length; i++) {
            var su = sddmUsers[i];
            if (!su || !su.user)
                continue;
            out.push(mergeUser(su));
        }
        users = out;
        var pick = 0;
        var last = bundle.lastUser ? String(bundle.lastUser) : "";
        if (last === "" && typeof userModel !== "undefined" && userModel && userModel.lastUser)
            last = String(userModel.lastUser);
        for (i = 0; i < out.length; i++) {
            if (out[i].user === last) {
                pick = i;
                break;
            }
        }
        userIdx = pick;
        applyLanguage();
    }

    function addSddmSession(entry) {
        var list = sddmSessions.slice();
        list.push(entry);
        list.sort(function (a, b) { return a.idx - b.idx; });
        sddmSessions = list;
        if (sddmSessions.length >= expectedSessions && expectedSessions > 0)
            buildSessions();
    }

    function buildSessions() {
        if (sessionsBuilt)
            return;
        sessionsBuilt = true;
        var count = expectedSessions > 0 ? expectedSessions : sddmSessions.length;
        var names = [];
        for (var i = 0; i < count; i++)
            names.push("");
        for (var j = 0; j < sddmSessions.length; j++)
            if (sddmSessions[j].idx >= 0 && sddmSessions[j].idx < count)
                names[sddmSessions[j].idx] = sddmSessions[j].name;
        sessions = names;
        var pick = -1;
        var lastSession = bundle.lastSession ? String(bundle.lastSession) : "";
        if (lastSession !== "") {
            for (i = 0; i < names.length; i++) {
                if (names[i] === lastSession) {
                    pick = i;
                    break;
                }
            }
        }
        if (pick < 0) {
            for (i = 0; i < names.length; i++) {
                if (/cutefish/i.test(names[i])) {
                    pick = i;
                    break;
                }
            }
        }
        if (pick < 0 && typeof sessionModel !== "undefined" && sessionModel && sessionModel.lastIndex >= 0
                && sessionModel.lastIndex < names.length)
            pick = sessionModel.lastIndex;
        sessionIdx = Math.max(0, pick);
    }
    property var sessions: []

    // ── look helpers ──
    function applyLanguage() {
        I18n.setLanguage(language);
    }

    function selectUser(i) {
        if (i === userIdx || busy || unlocking || i < 0 || i >= users.length)
            return;
        userIdx = i;
        pass = "";
        message = "";
        fails = 0;
        engaged = false;
        applyLanguage();
        root.forceActiveFocus();
    }

    function cycleSession() {
        if (busy || unlocking || sessions.length < 2)
            return;
        sessionIdx = (sessionIdx + 1) % sessions.length;
        root.forceActiveFocus();
    }

    function cycleLayout() {
        if (!layouts || layouts.length < 2 || typeof keyboard === "undefined" || !keyboard
                || typeof keyboard.setLayout !== "function")
            return;
        var cur = (keyboard.currentLayout || "").toLowerCase();
        var idx = 0;
        for (var i = 0; i < layouts.length; i++) {
            if (String(layouts[i]).toLowerCase() === cur) {
                idx = i;
                break;
            }
        }
        keyboard.setLayout(String(layouts[(idx + 1) % layouts.length]));
    }

    function poke() {
        engaged = true;
        idleTimer.restart();
    }

    function fail(msg) {
        pass = "";
        message = msg;
        fails++;
        msgTimer.restart();
    }

    function submit() {
        if (busy || unlocking)
            return;
        if (!cu || !cu.user) {
            fail(I18n.tr("No user to log in"));
            return;
        }
        if (pass.length === 0 && needsPassword) {
            poke();
            return;
        }
        message = "";
        busy = true;
        if (typeof sddm !== "undefined" && sddm && typeof sddm.login === "function") {
            sddm.login(cu.user, pass, sessionIdx);
        } else {
            busy = false;
            unlocking = true;
            unlockTimer.restart();
        }
    }

    // ── timers ──
    Timer { interval: 1000; running: true; repeat: true; triggeredOnStart: true; onTriggered: root.now = new Date() }
    Timer { id: idleTimer; interval: 9000; onTriggered: if (root.pass.length === 0 && !root.busy) root.engaged = false }
    Timer { id: msgTimer; interval: 3500; onTriggered: root.message = "" }
    Timer { id: showTimer; interval: 450; running: true; onTriggered: root.shown = true }
    Timer { id: modelFallback; interval: 120; running: true; onTriggered: { if (!root.usersBuilt) root.buildUsers(); if (!root.sessionsBuilt) root.buildSessions(); } }
    Timer { id: unlockTimer; interval: 430; onTriggered: root.unlocking = true }
    Timer { id: capsSoon; interval: 60; onTriggered: if (typeof keyboard !== "undefined" && keyboard) root.capsLock = keyboard.capsLock === true }

    // ── SDDM models (collected by hidden repeaters) ──
    Repeater {
        model: (typeof userModel !== "undefined") ? userModel : null
        delegate: Item {
            visible: false
            width: 0
            height: 0
            Component.onCompleted: {
                root.addSddmUser({
                    user: (typeof model.name !== "undefined" && model.name !== null) ? String(model.name) : "",
                    realName: (typeof model.realName !== "undefined" && model.realName !== null) ? String(model.realName) : "",
                    icon: (typeof model.icon !== "undefined" && model.icon !== null) ? String(model.icon) : "",
                    needsPassword: (typeof model.needsPassword !== "undefined") ? (model.needsPassword !== false) : true
                });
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
                root.addSddmSession({
                    idx: index,
                    name: (typeof model.name !== "undefined" && model.name !== null) ? String(model.name) : ("Session " + (index + 1))
                });
            }
        }
    }

    Connections {
        target: (typeof sddm !== "undefined") ? sddm : null
        function onLoginFailed() {
            root.busy = false;
            root.fail(I18n.tr("Incorrect password"));
            root.forceActiveFocus();
        }
        function onLoginSucceeded() {
            root.busy = false;
            root.unlocking = true;
        }
        function onInformationMessage(msg) {
            root.busy = false;
            if (msg && String(msg).length > 0)
                root.fail(String(msg));
        }
    }

    // ═════════════ BACKDROP ═════════════
    Rectangle { anchors.fill: parent; color: "#0b0b10" }

    Item {
        id: scene
        anchors.fill: parent

        Image {
            id: wall
            anchors.fill: parent
            source: root.wallpaperFile !== "" ? "file://" + root.wallpaperFile : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            sourceSize.width: Math.max(1, Math.min(root.width * 1.15, 2560))
            scale: root.unlocking ? 1.06 : (root.shown ? 1.0 : 1.09)
            Behavior on scale { NumberAnimation { duration: root.unlocking ? 520 : 650; easing.type: Easing.OutQuint } }
            onStatusChanged: if (status === Image.Ready || status === Image.Error) root.shown = true
        }
        // the wallpaper softens (no darkening) while you are entering the password
        MultiEffect {
            source: wall
            anchors.fill: wall
            scale: wall.scale
            blurEnabled: true
            blurMax: 48
            blur: root.engaged ? 0.55 : 0.0
            opacity: root.engaged ? 1 : 0
            visible: opacity > 0.002
            Behavior on blur { NumberAnimation { duration: 650; easing.type: Easing.OutQuint } }
            Behavior on opacity { NumberAnimation { duration: 650; easing.type: Easing.OutQuint } }
        }
        // top/bottom vignette so white text always reads, like the macOS lock screen
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.22) }
                GradientStop { position: 0.35; color: Qt.rgba(0, 0, 0, 0.0) }
                GradientStop { position: 0.72; color: Qt.rgba(0, 0, 0, 0.0) }
                GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.30) }
            }
        }
    }

    // shared, pre-blurred copy of the scene that every glass slab (and the clock) refracts
    ShaderEffectSource {
        id: sceneTex
        sourceItem: scene
        live: true
        visible: false
        textureSize: Qt.size(Math.max(1, Math.round(root.width / 2)), Math.max(1, Math.round(root.height / 2)))
    }
    MultiEffect {
        id: sceneBlurFx
        source: sceneTex
        width: sceneTex.textureSize.width
        height: sceneTex.textureSize.height
        blurEnabled: true
        blurMax: 32
        blur: 0.35
        autoPaddingEnabled: false
        visible: false
    }
    ShaderEffectSource {
        id: glassTex
        sourceItem: sceneBlurFx
        live: true
        mipmap: true
        visible: false
    }

    // ═════════════ STATUS (top right) ═════════════
    Row {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 14 * root.u
        anchors.rightMargin: 22 * root.u
        spacing: 12 * root.u
        opacity: root.shown && !root.unlocking ? 0.95 : 0
        Behavior on opacity { NumberAnimation { duration: 650; easing.type: Easing.OutQuint } }

        // wired network
        Canvas {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.status.ethernet === true && !(parseInt(root.status.wifiLevel) > 0)
            width: 18 * root.u
            height: 18 * root.u
            onWidthChanged: requestPaint()
            onPaint: {
                var c = getContext("2d"); c.reset();
                var s = width / 18;
                c.scale(s, s);
                c.strokeStyle = "white"; c.fillStyle = "white";
                c.lineWidth = 1.6; c.lineJoin = "round"; c.lineCap = "round";
                c.beginPath();
                c.moveTo(4, 5); c.lineTo(14, 5); c.lineTo(14, 11); c.lineTo(11.2, 11); c.lineTo(11.2, 13.4);
                c.lineTo(6.8, 13.4); c.lineTo(6.8, 11); c.lineTo(4, 11); c.closePath();
                c.stroke();
                c.beginPath(); c.moveTo(6.5, 8); c.lineTo(6.5, 11); c.moveTo(9, 8); c.lineTo(9, 11); c.moveTo(11.5, 8); c.lineTo(11.5, 11); c.stroke();
            }
        }
        // wifi: three arcs and a dot, like the lock screen's status icon
        Canvas {
            anchors.verticalCenter: parent.verticalCenter
            visible: parseInt(root.status.wifiLevel) > 0 || (parseInt(root.status.wifiLevel) === 0 && root.status.ethernet !== true)
            width: 18 * root.u
            height: 18 * root.u
            property int level: Math.max(0, parseInt(root.status.wifiLevel))
            onLevelChanged: requestPaint()
            onWidthChanged: requestPaint()
            onPaint: {
                var c = getContext("2d"); c.reset();
                var s = width / 18;
                c.scale(s, s);
                c.strokeStyle = "white"; c.fillStyle = "white"; c.lineWidth = 1.5; c.lineCap = "round";
                var arcs = level > 66 ? 3 : (level > 33 ? 2 : (level > 0 ? 1 : 0));
                var lv = parseInt(root.status.wifiLevel);
                if (arcs === 0 && lv <= 0) {
                    // wifi off / unknown: dot only
                    c.beginPath(); c.arc(9, 14, 1.4, 0, Math.PI * 2); c.fill();
                } else {
                    for (var i = 0; i < arcs; i++) {
                        var r = 3.2 + i * 3.3;
                        c.beginPath(); c.arc(9, 14, r, Math.PI * 1.25, Math.PI * 1.75); c.stroke();
                    }
                    c.beginPath(); c.arc(9, 14, 1.4, 0, Math.PI * 2); c.fill();
                }
            }
        }
        Row {
            visible: root.status.batteryPresent === true
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6 * root.u
            readonly property int pct: parseInt(root.status.batteryPct) || 0
            readonly property bool charging: root.status.charging === true
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: parent.pct + "%"
                color: "white"
                font.family: root.fam
                font.pixelSize: 13 * root.u
                font.weight: Font.Medium
            }
            Item {
                anchors.verticalCenter: parent.verticalCenter
                width: 27 * root.u
                height: 13 * root.u
                Rectangle {
                    id: batBody
                    width: parent.width - 3 * root.u
                    height: parent.height
                    radius: 4 * root.u
                    color: "transparent"
                    border.width: 1.2
                    border.color: Qt.rgba(1, 1, 1, 0.55)
                    Rectangle {
                        x: 2 * root.u
                        y: 2 * root.u
                        height: parent.height - 4 * root.u
                        width: Math.max(2, (parent.width - 4 * root.u) * parent.parent.parent.pct / 100)
                        radius: 2 * root.u
                        color: parent.parent.parent.charging ? "#34c759" : (parent.parent.parent.pct <= 20 ? "#ff453a" : "white")
                    }
                }
                Rectangle {
                    x: batBody.width + 1 * root.u
                    anchors.verticalCenter: batBody.verticalCenter
                    width: 1.6 * root.u
                    height: 4.5 * root.u
                    radius: 1
                    color: Qt.rgba(1, 1, 1, 0.55)
                }
            }
        }
    }

    // ═════════════ CLOCK ═════════════
    Item {
        id: clock
        anchors.horizontalCenter: parent.horizontalCenter
        y: (root.shown && !root.unlocking ? 0.075 : 0.035) * root.height
        width: Math.max(dateTxt.implicitWidth, timeItem.width)
        height: dateTxt.implicitHeight + timeItem.y - dateTxt.height + timeItem.height
        opacity: root.shown && !root.unlocking ? 1 : 0
        Behavior on y { NumberAnimation { duration: root.unlocking ? 420 : 650; easing.type: Easing.OutQuint } }
        Behavior on opacity { NumberAnimation { duration: root.unlocking ? 300 : 650; easing.type: Easing.OutQuint } }

        Text {
            id: dateTxt
            horizontalAlignment: Text.AlignHCenter
            renderType: Text.NativeRendering
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.now.toLocaleDateString(I18n.locale(), root.ckShortDate ? Locale.ShortFormat : Locale.LongFormat)
            color: Qt.rgba(1, 1, 1, 0.92)
            font.family: root.ckFont === "serif" && root.ckFontOk ? "Noto Serif Display" : root.fam
            font.pixelSize: (root.ckShortDate ? 23 : 25) * root.u
            font.weight: Font.DemiBold
            layer.enabled: true
            layer.effect: MultiEffect { shadowEnabled: true; shadowBlur: 0.6; shadowOpacity: 0.25; shadowVerticalOffset: 1 }
        }

        // big translucent glass clock: the text is a mask, glasstext.frag refracts the wallpaper through it
        Item {
            id: timeItem
            anchors.top: dateTxt.bottom
            anchors.topMargin: -14 * root.u
            anchors.horizontalCenter: parent.horizontalCenter
            width: timeTxt.implicitWidth + 40
            height: timeTxt.implicitHeight
            readonly property real mp: Math.max(48 * root.u, root.clockPx * 0.5)

            Text {
                id: timeTxt
                anchors.centerIn: parent
                horizontalAlignment: Text.AlignHCenter
                text: root.use24h ? Qt.formatTime(root.now, "H:mm") : ((root.now.getHours() % 12) || 12) + Qt.formatTime(root.now, ":mm")
                color: "white"
                font.family: root.ckFamily
                font.pixelSize: root.clockPx
                font.weight: Font.Bold
                font.variableAxes: ({ "wght": root.clockWght })
                font.letterSpacing: (root.ckWeight < 330 ? 0 : -1.5) * root.u
                renderType: Text.QtRendering
                visible: false
            }
            ShaderEffectSource {
                id: timeMaskRaw
                sourceItem: timeTxt
                hideSource: true
                visible: false
                smooth: true
                sourceRect: Qt.rect(-timeItem.mp, -timeItem.mp, timeTxt.width + 2 * timeItem.mp, timeTxt.height + 2 * timeItem.mp)
            }
            MultiEffect {
                id: timeMaskFx
                width: timeMaskRaw.sourceRect.width
                height: timeMaskRaw.sourceRect.height
                source: timeMaskRaw
                blurEnabled: true
                blurMax: 48
                blur: 0
                autoPaddingEnabled: false
                visible: false
            }
            ShaderEffectSource { id: timeMask; sourceItem: timeMaskFx; visible: false; smooth: true }
            // a LIGHTLY blurred copy of the digits: only used to find the thin glass rim along the edges
            MultiEffect {
                id: timeHeightFx
                width: timeMaskFx.width
                height: timeMaskFx.height
                source: timeMask
                blurEnabled: true
                blurMax: 16
                blur: Math.max(0.12, Math.min(0.6, root.clockPx * (root.ckWeight < 330 ? 0.02 : 0.04) / 16))
                autoPaddingEnabled: false
                visible: false
            }
            ShaderEffectSource { id: timeHeight; sourceItem: timeHeightFx; visible: false; smooth: true }
            // soft shadow under the glass digits so they lift off light wallpapers too
            MultiEffect {
                x: timeTxt.x - timeItem.mp
                y: timeTxt.y - timeItem.mp + 8 * root.u
                width: timeMaskFx.width
                height: timeMaskFx.height
                source: timeMask
                blurEnabled: true
                blurMax: 64
                blur: 1.0
                colorization: 1.0
                colorizationColor: "black"
                brightness: -1.0
                opacity: root.ckGlass ? 0.22 : 0.12
            }
            ShaderEffect {
                id: timeGlass
                x: timeTxt.x - timeItem.mp
                y: timeTxt.y - timeItem.mp
                width: timeMaskFx.width
                height: timeMaskFx.height
                fragmentShader: Qt.resolvedUrl("glasstext.frag.qsb")
                readonly property point fp: timeGlass.mapToItem(root, 0, 0)
                property variant src: glassTex
                property variant mask: timeMask
                property variant hmap: timeHeight
                property vector2d itemSize: Qt.vector2d(width, height)
                property vector2d srcSize: Qt.vector2d(root.width, root.height)
                property vector2d srcOffset: Qt.vector2d(fp.x, fp.y)
                property real mode: root.ckGlass ? 1 : 0
                property real intensity: root.ckGlass ? root.ckIntensity : 0.55 + 0.4 * root.ckIntensity
                property real refract: (6 + 4 * (1 - root.ckIntensity)) * root.u
                property real bevel: 4.5
                property color tint: root.ckTint
                property vector2d lightDir: Qt.vector2d(root.lightX, root.lightY)
                onStatusChanged: if (status === ShaderEffect.Error) console.log("[cutefish-greeter] clock shader:", log)
            }
            // fallback when the shader is missing
            Text {
                visible: timeGlass.status === ShaderEffect.Error
                anchors.fill: timeTxt
                text: timeTxt.text
                font: timeTxt.font
                horizontalAlignment: Text.AlignHCenter
                color: Qt.rgba(1, 1, 1, 0.85)
            }
        }
    }

    // ── clock style (Settings → Login Manager → Clock) ──
    readonly property var ckCfg: (cu && cu.clock) ? cu.clock : ({})
    readonly property string ckFont: ["rounded", "serif", "inter"].indexOf(ckCfg.f) >= 0 ? ckCfg.f : "rounded"
    readonly property bool ckFontOk: {
        var want = ckFont === "serif" ? "Noto Serif Display" : (ckFont === "inter" ? "Open Runde" : "Nunito");
        return Qt.fontFamilies().indexOf(want) >= 0;
    }
    readonly property string ckFamily: !ckFontOk ? "Open Runde"
        : (ckFont === "serif" ? "Noto Serif Display" : (ckFont === "inter" ? "Open Runde" : "Nunito"))
    readonly property int ckWeight: (typeof ckCfg.w === "number" && ckCfg.w >= 100 && ckCfg.w <= 1000) ? ckCfg.w : 680
    readonly property bool ckGlass: ckCfg.m !== "solid"
    readonly property real ckIntensity: typeof ckCfg.i === "number" ? Math.max(0, Math.min(1, ckCfg.i))
                                        : (ckCfg.m === "liquid" ? 0.12 : (ckCfg.m === "solid" ? 0.8 : 0.6))
    readonly property color ckTint: (typeof ckCfg.c === "string" && ckCfg.c !== "") ? ckCfg.c : "#FFFFFF"
    readonly property bool ckShortDate: ckCfg.d === "short"
    readonly property real ckBase: (ckFont === "serif" ? 168 : (ckFont === "rounded" ? 176 : 172))
                                   * (ckWeight < 330 ? 1.12 : 1.0)
    readonly property real clockPx: ckBase * u
    readonly property real clockWght: ckWeight
    property real lightX: -0.6
    property real lightY: -0.8
    Behavior on lightX { NumberAnimation { duration: 900; easing.type: Easing.OutCubic } }
    Behavior on lightY { NumberAnimation { duration: 900; easing.type: Easing.OutCubic } }
    HoverHandler { id: lightHover }
    Timer {
        interval: 80
        repeat: true
        running: lightHover.hovered && root.ckGlass
        onTriggered: {
            var c = clock.mapToItem(root, clock.width / 2, clock.height / 2);
            var dx = c.x - lightHover.point.position.x;
            var dy = c.y - lightHover.point.position.y;
            var l = Math.sqrt(dx * dx + dy * dy) || 1;
            root.lightX = -dx / l;
            root.lightY = Math.min(-0.25, -dy / l);
        }
    }

    // ═════════════ LOGIN COLUMN ═════════════
    Column {
        id: login
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height - login.height - (root.shown && !root.unlocking ? 78 : 30) * root.u
        spacing: 10 * root.u
        opacity: root.shown && !root.unlocking ? 1 : 0
        Behavior on y { NumberAnimation { duration: root.unlocking ? 380 : 650; easing.type: Easing.OutQuint } }
        Behavior on opacity { NumberAnimation { duration: root.unlocking ? 260 : 650; easing.type: Easing.OutQuint } }

        // avatar
        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 70 * root.u
            height: width
            scale: root.engaged ? 1.0 : 0.94
            Behavior on scale { NumberAnimation { duration: 650; easing.type: Easing.OutQuint } }
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: Qt.rgba(1, 1, 1, 0.16)
                Text {
                    anchors.centerIn: parent
                    visible: avatarImg.status !== Image.Ready
                    text: (root.userName || "?").charAt(0).toUpperCase()
                    color: "white"
                    font.family: root.fam
                    font.pixelSize: 30 * root.u
                    font.weight: Font.DemiBold
                }
            }
            Item {
                id: avMask
                anchors.fill: parent
                visible: false
                layer.enabled: true
                layer.smooth: true
                Rectangle { anchors.fill: parent; radius: width / 2; color: "black" }
            }
            Image {
                id: avatarImg
                anchors.fill: parent
                source: (root.cu && root.cu.avatar) ? root.cu.avatar : ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
                mipmap: true
                sourceSize: Qt.size(256, 256)
                layer.enabled: true
                layer.smooth: true
                layer.effect: MultiEffect { maskEnabled: true; maskSource: avMask; maskThresholdMin: 0.5; maskSpreadAtMin: 1.0 }
            }
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: "transparent"
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.22)
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.userName
            color: "white"
            font.family: root.fam
            font.pixelSize: 15 * root.u
            font.weight: Font.DemiBold
            layer.enabled: true
            layer.effect: MultiEffect { shadowEnabled: true; shadowBlur: 0.5; shadowOpacity: 0.3; shadowVerticalOffset: 1 }
        }

        // password pill
        Item {
            id: pwBox
            anchors.horizontalCenter: parent.horizontalCenter
            width: (root.pass.length > 0 || root.engaged ? 236 : 210) * root.u
            height: 36 * root.u
            Behavior on width { NumberAnimation { duration: 450; easing.type: Easing.OutQuint } }
            readonly property bool pressed: pwMa.pressed || root.enterHeld
            transform: [
                Translate { id: shakeT; x: 0 },
                Scale {
                    origin.x: pwBox.width / 2
                    origin.y: pwBox.height / 2
                    xScale: pwBox.pressed ? 1.045 : 1.0
                    yScale: pwBox.pressed ? 0.86 : 1.0
                    Behavior on xScale { NumberAnimation { duration: pwBox.pressed ? 140 : 420; easing.type: Easing.OutQuint } }
                    Behavior on yScale { NumberAnimation { duration: pwBox.pressed ? 140 : 420; easing.type: Easing.OutQuint } }
                }
            ]

            SequentialAnimation {
                id: shake
                NumberAnimation { target: shakeT; property: "x"; to: -16 * root.u; duration: 55; easing.type: Easing.OutQuint }
                NumberAnimation { target: shakeT; property: "x"; to: 14 * root.u; duration: 80; easing.type: Easing.InOutQuad }
                NumberAnimation { target: shakeT; property: "x"; to: -10 * root.u; duration: 75; easing.type: Easing.InOutQuad }
                NumberAnimation { target: shakeT; property: "x"; to: 7 * root.u; duration: 70; easing.type: Easing.InOutQuad }
                NumberAnimation { target: shakeT; property: "x"; to: -3 * root.u; duration: 65; easing.type: Easing.InOutQuad }
                NumberAnimation { target: shakeT; property: "x"; to: 0; duration: 90; easing.type: Easing.OutQuint }
            }
            Connections { target: root; function onFailsChanged() { if (root.fails > 0) shake.restart(); } }

            Item {
                id: pwGlow
                anchors.fill: parent
                opacity: 0
                RectangularShadow { anchors.fill: parent; radius: height / 2; blur: 26 * root.u; spread: 2 * root.u; color: Qt.rgba(1, 1, 1, 0.55) }
            }

            Glass {
                anchors.fill: parent
                src: glassTex
                frame: root
                cornerR: height / 2
                thickness: 18
                tint: 0.50
                shadowAmt: 0.4
            }
            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: "transparent"
                border.width: 1.5
                border.color: "white"
                opacity: pwGlow.opacity * 0.9
            }
            MouseArea {
                id: pwMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.IBeamCursor
                onPressed: { root.forceActiveFocus(); root.poke(); }
                onClicked: {
                    if (!goBtn.on)
                        return;
                    var mx = mouseX, my = mouseY;
                    if (mx >= goBtn.x - 2 * root.u && mx <= goBtn.x + goBtn.width + 4 * root.u
                            && my >= goBtn.y - 4 * root.u && my <= goBtn.y + goBtn.height + 4 * root.u)
                        root.submit();
                }
            }
            ContourGlow {
                cornerR: pwBox.height / 2
                hovered: pwMa.containsMouse || pwBox.pressed
                boost: pwBox.pressed ? 1.6 : 1.0
                at: pwMa.containsMouse ? Qt.point(pwMa.mouseX, pwMa.mouseY) : Qt.point(pwBox.width / 2, 0)
                glowColor: "white"
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 16 * root.u
                anchors.verticalCenter: parent.verticalCenter
                text: I18n.tr("Enter Password")
                color: Qt.rgba(1, 1, 1, 0.62)
                font.family: root.fam
                font.pixelSize: 14 * root.u
                opacity: root.pass.length === 0 ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 140 } }
            }

            // password dots: one entry per character, the newest dot grows in
            ListModel { id: dotModel }
            function syncDots() {
                var want = root.pass.length, alive = 0, i;
                for (i = 0; i < dotModel.count; i++) if (!dotModel.get(i).dying) alive++;
                while (alive < want) { dotModel.append({ dying: false }); alive++; }
                for (i = dotModel.count - 1; i >= 0 && alive > want; i--)
                    if (!dotModel.get(i).dying) { dotModel.setProperty(i, "dying", true); alive--; }
            }
            Connections { target: root; function onPassChanged() { pwBox.syncDots(); } }
            Item {
                anchors.left: parent.left
                anchors.leftMargin: 16 * root.u
                anchors.right: root.capsLock ? capsIcon.left : goBtn.left
                anchors.rightMargin: 8 * root.u
                anchors.verticalCenter: parent.verticalCenter
                height: 12 * root.u
                clip: true
                Row {
                    id: dotRow
                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.min(0, parent.width - width)
                    Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                    Repeater {
                        model: dotModel
                        delegate: Item {
                            id: dotCell
                            required property int index
                            required property bool dying
                            readonly property real step: 12 * root.u
                            property real grow: 0
                            width: step * grow
                            height: 12 * root.u
                            Component.onCompleted: grow = 1
                            onDyingChanged: if (dying) { grow = 0; dotGone.start(); }
                            Behavior on grow { NumberAnimation { duration: dotCell.dying ? 200 : 240; easing.type: Easing.OutCubic } }
                            Rectangle {
                                x: 2.5 * root.u
                                anchors.verticalCenter: parent.verticalCenter
                                width: 7 * root.u
                                height: width
                                radius: width / 2
                                color: "white"
                                opacity: dotCell.grow
                                scale: 0.35 + 0.65 * dotCell.grow
                            }
                            Timer {
                                id: dotGone
                                interval: 230
                                onTriggered: {
                                    for (var i = dotModel.count - 1; i >= 0; i--)
                                        if (dotModel.get(i).dying) { dotModel.remove(i); break; }
                                }
                            }
                        }
                    }
                }
            }

            // Caps Lock indicator, macOS style: the ⇪ symbol inside the field, left of the arrow
            Item {
                id: capsIcon
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: goBtn.on ? goBtn.left : parent.right
                anchors.rightMargin: goBtn.on ? 6 * root.u : 12 * root.u
                width: 18 * root.u
                height: width
                opacity: root.capsLock ? 0.9 : 0
                scale: root.capsLock ? 1 : 0.5
                Behavior on opacity { NumberAnimation { duration: 180 } }
                Behavior on scale { NumberAnimation { duration: 300; easing.type: Easing.OutQuint } }
                Canvas {
                    anchors.fill: parent
                    onWidthChanged: requestPaint()
                    onPaint: {
                        var c = getContext("2d"); c.reset();
                        var s = width / 18;
                        c.scale(s, s);
                        c.strokeStyle = "white"; c.fillStyle = "white";
                        c.lineWidth = 1.5; c.lineJoin = "round"; c.lineCap = "round";
                        c.beginPath();
                        c.moveTo(9, 2.2); c.lineTo(15.6, 9.2); c.lineTo(12, 9.2); c.lineTo(12, 12.4);
                        c.lineTo(6, 12.4); c.lineTo(6, 9.2); c.lineTo(2.4, 9.2); c.closePath();
                        c.stroke();
                        c.beginPath(); c.moveTo(6, 15.4); c.lineTo(12, 15.4); c.stroke();
                    }
                }
            }

            // arrow / spinner on the right
            Item {
                id: goBtn
                anchors.right: parent.right
                anchors.rightMargin: 6 * root.u
                anchors.verticalCenter: parent.verticalCenter
                width: 24 * root.u
                height: width
                readonly property bool on: root.pass.length > 0 || root.busy
                opacity: on ? 1 : 0
                scale: on ? 1 : 0.4
                Behavior on opacity { NumberAnimation { duration: 200 } }
                Behavior on scale { NumberAnimation { duration: 340; easing.type: Easing.OutQuint } }
                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: Qt.rgba(1, 1, 1, goMa.pressed ? 0.42 : 0.26)
                    visible: !root.busy
                }
                Canvas {
                    id: arrow
                    anchors.fill: parent
                    visible: !root.busy
                    onPaint: {
                        var c = getContext("2d"); c.reset();
                        var w = width;
                        c.strokeStyle = "white";
                        c.lineWidth = Math.max(1.6, w * 0.085);
                        c.lineCap = "round";
                        c.lineJoin = "round";
                        c.beginPath(); c.moveTo(w * 0.28, w * 0.5); c.lineTo(w * 0.72, w * 0.5); c.stroke();
                        c.beginPath(); c.moveTo(w * 0.53, w * 0.31); c.lineTo(w * 0.72, w * 0.5); c.lineTo(w * 0.53, w * 0.69); c.stroke();
                    }
                    onWidthChanged: requestPaint()
                }
                Canvas {
                    anchors.fill: parent
                    visible: root.busy
                    onPaint: {
                        var c = getContext("2d"); c.reset();
                        var w = width;
                        c.strokeStyle = "white";
                        c.lineWidth = Math.max(1.6, w * 0.09);
                        c.lineCap = "round";
                        c.beginPath(); c.arc(w / 2, w / 2, w * 0.36, 0, Math.PI * 1.4); c.stroke();
                    }
                    onWidthChanged: requestPaint()
                    RotationAnimator on rotation { from: 0; to: 360; duration: 800; loops: Animation.Infinite; running: root.busy }
                }
                MouseArea {
                    id: goMa
                    anchors.fill: parent
                    anchors.margins: -4 * root.u
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    preventStealing: true
                    onPressed: { root.forceActiveFocus(); root.poke(); }
                    onClicked: root.submit()
                }
            }
        }

        // hint / error line
        Text {
            horizontalAlignment: Text.AlignHCenter
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.message !== "" ? root.message : I18n.tr("Enter your password to unlock")
            color: root.message !== "" ? Qt.rgba(1, 0.78, 0.76, 0.95) : Qt.rgba(1, 1, 1, 0.55)
            font.family: root.fam
            font.pixelSize: 12 * root.u
            opacity: root.engaged || root.message !== "" ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 300 } }
        }
    }

    // ═════════════ BOTTOM CHIPS ═════════════
    component Chip: Rectangle {
        id: chip
        property string label: ""
        property bool active: false
        property real u: 1
        signal clicked()
        implicitWidth: lbl.implicitWidth + 30 * u
        implicitHeight: 38 * u
        radius: height / 2
        color: cma.containsMouse ? Qt.rgba(1, 1, 1, 0.30) : Qt.rgba(1, 1, 1, active ? 0.24 : 0.14)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, active ? 0.55 : 0.2)
        Behavior on color { ColorAnimation { duration: 120 } }
        Text {
            id: lbl
            anchors.centerIn: parent
            text: chip.label
            color: "white"
            opacity: 0.94
            font.family: "Open Runde"
            font.pixelSize: 15 * chip.u
        }
        MouseArea {
            id: cma
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.clicked()
        }
    }

    Item {
        anchors.fill: parent
        z: 20
        visible: root.shown && !root.unlocking
        opacity: root.shown && !root.unlocking ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 650; easing.type: Easing.OutQuint } }

        // session + keyboard layout, along the left edge
        Row {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.leftMargin: 32 * root.u
            anchors.bottomMargin: 30 * root.u
            spacing: 10 * root.u

            Chip {
                visible: root.sessions.length > 1
                u: root.u
                label: root.sessions.length > 0 ? String(root.sessions[Math.min(root.sessionIdx, root.sessions.length - 1)]) : ""
                onClicked: { root.cycleSession(); root.forceActiveFocus(); }
            }
            Chip {
                visible: root.layouts.length > 0 && root.layoutLabel !== ""
                u: root.u
                label: root.layoutLabel
                onClicked: { root.cycleLayout(); root.forceActiveFocus(); }
            }
        }

        // users, centered along the bottom edge
        Row {
            visible: root.users.length > 1
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 30 * root.u
            spacing: 10 * root.u
            Repeater {
                model: root.users
                delegate: Chip {
                    required property var modelData
                    required property int index
                    u: root.u
                    label: modelData.name || modelData.user
                    active: index === root.userIdx
                    onClicked: { root.selectUser(index); root.forceActiveFocus(); }
                }
            }
        }

        // power, along the right edge
        Row {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 32 * root.u
            anchors.bottomMargin: 30 * root.u
            spacing: 10 * root.u
            Chip {
                u: root.u
                label: I18n.tr("Sleep")
                onClicked: if (typeof sddm !== "undefined" && sddm && sddm.canSuspend) sddm.suspend()
            }
            Chip {
                u: root.u
                label: I18n.tr("Restart")
                onClicked: if (typeof sddm !== "undefined" && sddm && sddm.canReboot) sddm.reboot()
            }
            Chip {
                u: root.u
                label: I18n.tr("Shut Down")
                onClicked: if (typeof sddm !== "undefined" && sddm && sddm.canPowerOff) sddm.powerOff()
            }
        }
    }

    // ═════════════ INPUT ═════════════
    Keys.onReleased: function (event) {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (!event.isAutoRepeat)
                root.enterHeld = false;
        }
    }
    Keys.onPressed: function (event) {
        root.poke();
        if (event.key === Qt.Key_CapsLock)
            capsSoon.restart();
        if (root.busy || root.unlocking) {
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.enterHeld = true;
            if (event.isAutoRepeat) {
                event.accepted = true;
                return;
            }
            root.submit();
        } else if (event.key === Qt.Key_Escape) {
            root.pass = "";
        } else if (event.key === Qt.Key_Backspace) {
            if (event.modifiers & Qt.ControlModifier)
                root.pass = "";
            else
                root.pass = root.pass.slice(0, -1);
        } else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_U) {
            root.pass = "";
        } else if (event.text !== "" && event.text.charCodeAt(0) >= 32 && !(event.modifiers & Qt.ControlModifier)) {
            root.pass += event.text;
            root.message = "";
        }
        event.accepted = true;
    }

    MouseArea {
        anchors.fill: parent
        z: -1
        hoverEnabled: true
        property point last: Qt.point(-1, -1)
        onPositionChanged: function (mouse) {
            if (last.x >= 0 && (Math.abs(mouse.x - last.x) > 2 || Math.abs(mouse.y - last.y) > 2))
                root.poke();
            last = Qt.point(mouse.x, mouse.y);
        }
        onClicked: { root.forceActiveFocus(); root.poke(); }
    }

    onShownChanged: if (shown) root.forceActiveFocus()
    Component.onCompleted: {
        showTimer.restart();
        root.forceActiveFocus();
    }
}
