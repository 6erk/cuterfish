#!/usr/bin/env python3
"""Build the Cuterfish Debian 13 packages from the staged install trees.

Each project is installed with DESTDIR=<stage>/<project>, so one directory per
package.  This script turns those trees into .deb files, works out the shared
library dependencies with ldd + dpkg -S (our own libraries map to our own
packages), adds the Qt/QML runtime packages that are loaded at run time, writes
a Packages index and SHA256SUMS.

Run inside Debian 13 after the build.  It needs no root.
"""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

VERSION = "1.0.0"
MAINTAINER = "Berk <153332246+6erk@users.noreply.github.com>"

# QML/runtime modules every Qt Quick app may load at run time (not visible to
# ldd).  Unknown package names are checked against the Debian archive and
# dropped with a warning instead of producing an uninstallable package.
QT_COMMON = [
    "qml6-module-qtquick",
    "qml6-module-qtquick-controls",
    "qml6-module-qtquick-layouts",
    "qml6-module-qtquick-templates",
    "qml6-module-qtquick-window",
    "qml6-module-qtqml-workerscript",
    "qml6-module-qtquick-dialogs",
    "qml6-module-qtquick-shapes",
    "qml6-module-qtqml-models",
    "qml6-module-qtqml",
    "qml6-module-qt-labs-platform",
    "qml6-module-qt-labs-folderlistmodel",
    "qml6-module-qt-labs-settings",
    "qml6-module-qt5compat",
]

# name: (stage dir, short description, extra Depends, long description)
PACKAGES = {
    "cutefish-toolkit": (
        "cutefish-toolkit",
        "Cutefish toolkit library (Skia based)",
        [],
        "The Cutefish UI toolkit: windowing, widgets, image codecs, Skia rendering and Wayland/XDG helpers.",
    ),
    "cutefish-framework": (
        "cutefish-framework",
        "Cutefish framework library (QML widgets and PDF)",
        ["cutefish-toolkit"],
        "The Cutefish application framework: QML components, platform services and the PDF library built on PDFium.",
    ),
    "cutefish-qt-plugins": (
        "qt-plugins",
        "Qt 6 platform theme plugins for Cutefish",
        ["cutefish-toolkit", "cutefish-framework"],
        "Qt 6 platform theme and style plugins that give Qt applications the Cutefish look.",
    ),
    "cutefish-icons": (
        "icons",
        "Cutefish icon theme",
        ["hicolor-icon-theme"],
        "The Cutefish icon theme used by the desktop, applications and the menu bar.",
    ),
    "cutefish-wallpapers": (
        "wallpapers",
        "Cutefish wallpapers and user avatars",
        [],
        "The Cutefish 1.0 wallpapers and the avatar pictures shown in Settings and on the login screen.",
    ),
    "cutefish-core": (
        "cutefish-core",
        "Cutefish core services and session",
        ["cutefish-toolkit", "cutefish-framework", "cutefish-icons"],
        "The Cutefish session, services, screen recorder, privacy switch, polkit agent and application runtime.",
    ),
    "cutefish-filemanager": (
        "filemanager",
        "Cutefish file manager",
        ["cutefish-toolkit", "cutefish-framework"],
        "Cutefish Files with the Cuterfish overlay: zoom, cards view, file dialog cards view and Send via Drop.",
    ),
    "cutefish-terminal": (
        "terminal",
        "Cutefish terminal emulator",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish terminal, built with libghostty-vt and the Cuterfish overlay.",
    ),
    "cutefish-portal": (
        "xdg-desktop-portal-cutefish",
        "XDG desktop portal for Cutefish",
        ["cutefish-toolkit", "cutefish-framework"],
        "The XDG desktop portal backend used by sandboxed and portal-aware applications on Cutefish.",
    ),
    "cutefish-settings": (
        "settings",
        "Cutefish Settings",
        ["cutefish-toolkit", "cutefish-framework", "cutefish-core"],
        "Cutefish Settings with the Cuterfish overlay: menu bar, dock and desktop, notifications, Login Manager live preview and more.",
    ),
    "cutefish-system-monitor": (
        "system-monitor",
        "Cutefish system monitor",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish system monitor application.",
    ),
    "cutefish-text-editor": (
        "text-editor",
        "Cutefish text editor",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish text editor application.",
    ),
    "cutefish-video-player": (
        "video-player",
        "Cutefish video player",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish video player application.",
    ),
    "cutefish-calendar": (
        "calendar",
        "Cutefish calendar",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish calendar application.",
    ),
    "cutefish-calculator": (
        "calculator",
        "Cutefish calculator",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish calculator application.",
    ),
    "cutefish-clock": (
        "clock",
        "Cutefish clock",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish clock application with world clock, alarms, stopwatch and timers.",
    ),
    "cutefish-disk-utility": (
        "disk-utility",
        "Cutefish disk utility",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish disk and partition utility.",
    ),
    "cutefish-preview": (
        "preview",
        "Cutefish image and document preview",
        ["cutefish-toolkit", "cutefish-framework"],
        "The Cutefish preview and viewer application.",
    ),
    "cutefish-compositor": (
        "cutefish-compositor",
        "Cutefish Wayland compositor (Cuterfish overlay, Spotlight included)",
        ["cutefish-toolkit", "cutefish-framework", "cutefish-icons"],
        "The Cutefish Wayland compositor with the Cuterfish overlay: glass menu bar, Control Center, overview, tiling, dock, Launchpad, notifications, Spotlight, smooth window moves and the login handover.",
    ),
    "cutefish-aeri": (
        "cutefish-aeri",
        "Aeri - YouTube Music player with the Cutefish look",
        [],
        "Aeri (ytm-rs with the Cutefish theme): a native YouTube Music player in Rust and egui.",
    ),
    "cutefish-drop": (
        "cutefish-drop",
        "Drop - local file transfer app for Cutefish",
        ["cutefish-toolkit"],
        "Drop, a LocalSend fork with the Cutefish look, the name Drop and the round orbit-ring logo: send files and messages to nearby devices over the local network. Native C++20/Skia app.",
    ),
}

META_FULL = [
    "cutefish-toolkit", "cutefish-framework", "cutefish-qt-plugins", "cutefish-icons",
    "cutefish-wallpapers", "cutefish-core", "cutefish-filemanager", "cutefish-terminal",
    "cutefish-portal", "cutefish-settings", "cutefish-system-monitor", "cutefish-text-editor",
    "cutefish-video-player", "cutefish-calendar", "cutefish-calculator", "cutefish-clock",
    "cutefish-disk-utility", "cutefish-preview", "cutefish-compositor",
]
META_MINIMAL = [
    "cutefish-toolkit", "cutefish-framework", "cutefish-icons", "cutefish-wallpapers",
    "cutefish-core", "cutefish-filemanager", "cutefish-terminal", "cutefish-portal",
    "cutefish-settings", "cutefish-compositor",
]

# Desktop packages that are Qt Quick applications and need the QML modules.
QML_PKGS = {
    "cutefish-framework", "cutefish-qt-plugins", "cutefish-core", "cutefish-filemanager",
    "cutefish-terminal", "cutefish-portal", "cutefish-settings", "cutefish-system-monitor",
    "cutefish-text-editor", "cutefish-video-player", "cutefish-calendar", "cutefish-calculator",
    "cutefish-clock", "cutefish-disk-utility", "cutefish-preview", "cutefish-compositor",
}

# Runtime packages the desktop session expects (mirrors APT_RUNTIME_PKGS in
# features/desktop/install.sh plus the Qt runtime pieces).
SESSION_DEPS = [
    "seatd", "accountsservice", "polkitd", "gsettings-desktop-schemas", "dconf-cli",
    "libglib2.0-bin", "xdg-user-dirs", "xdg-utils", "jq", "network-manager", "bluez",
    "upower", "power-profiles-daemon", "udisks2", "fuse3", "pipewire", "pipewire-pulse",
    "wireplumber", "gnome-keyring", "xdg-desktop-portal", "xdg-desktop-portal-gtk",
    "adwaita-icon-theme", "desktop-file-utils", "hicolor-icon-theme", "shared-mime-info",
    "gvfs", "gvfs-backends", "e2fsprogs", "exfatprogs", "dosfstools", "ntfs-3g",
    "btrfs-progs", "xfsprogs",
]


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, text=True, capture_output=True, **kw)


def package_available(name):
    r = subprocess.run(["apt-cache", "show", name], capture_output=True, text=True)
    return r.returncode == 0 and "Package:" in r.stdout


def is_elf(path):
    try:
        with open(path, "rb") as fh:
            return fh.read(4) == b"\x7fELF"
    except OSError:
        return False


def collect_lib_map(stage_root):
    """Map soname / file name of every library in our stage to its package."""
    stage_to_pkg = {spec[0]: name for name, spec in PACKAGES.items()}
    lib_map = {}
    for stage_sub in os.listdir(stage_root):
        root = os.path.join(stage_root, stage_sub)
        pkg = stage_to_pkg.get(stage_sub, stage_sub)
        if not os.path.isdir(root):
            continue
        for dirpath, _dirs, files in os.walk(root):
            for name in files:
                if ".so" not in name:
                    continue
                full = os.path.join(dirpath, name)
                lib_map[name] = pkg
                if os.path.islink(full):
                    target = os.path.basename(os.readlink(full))
                    lib_map.setdefault(target, pkg)
    return lib_map


_owner_cache = {}


def owner_of_path(path):
    """Debian package that owns a file path, or None."""
    if path in _owner_cache:
        return _owner_cache[path]
    owner = None
    for candidate in (path, os.path.realpath(path)):
        r = subprocess.run(["dpkg", "-S", candidate], capture_output=True, text=True)
        if r.returncode == 0 and ":" in r.stdout:
            pkg = r.stdout.split(":", 1)[0].strip().split(",")[0]
            owner = pkg.split(":", 1)[0]
            break
    _owner_cache[path] = owner
    return owner


def elf_depends(pkgroot, lib_map, self_pkg):
    deps = set()
    missing = set()
    for dirpath, _dirs, files in os.walk(pkgroot):
        for name in files:
            full = os.path.join(dirpath, name)
            if os.path.islink(full) or not is_elf(full):
                continue
            r = subprocess.run(["ldd", full], capture_output=True, text=True)
            for line in r.stdout.splitlines():
                line = line.strip()
                if "=>" in line:
                    left, right = line.split("=>", 1)
                    soname = left.strip().split()[0]
                    right = right.strip()
                    if right.startswith("not found"):
                        if soname in lib_map:
                            if lib_map[soname] != self_pkg:
                                deps.add(lib_map[soname])
                        else:
                            missing.add(soname)
                        continue
                    path = right.split()[0]
                    owner = owner_of_path(path)
                    if owner:
                        bowner = owner.split("|")[0]
                        if bowner not in PACKAGES:
                            deps.add(bowner)
                        elif bowner != self_pkg:
                            deps.add(bowner)
                    elif soname in lib_map:
                        if lib_map[soname] != self_pkg:
                            deps.add(lib_map[soname])
    return deps, missing


def dir_size_kib(root):
    total = 0
    for dirpath, _dirs, files in os.walk(root):
        for name in files:
            full = os.path.join(dirpath, name)
            if os.path.islink(full):
                total += len(os.readlink(full))
            else:
                total += os.path.getsize(full)
    return max(1, (total + 1023) // 1024)


def build_package(name, stage_dir, out_dir, lib_map, version, qt_deps):
    root = os.path.join(out_dir, "work", name)
    if os.path.exists(root):
        shutil.rmtree(root)
    shutil.copytree(stage_dir, root, symlinks=True, dirs_exist_ok=True)
    # Strip any build-only leftovers.
    for junk in ("DEBIAN",):
        p = os.path.join(root, junk)
        if os.path.isdir(p):
            shutil.rmtree(p)
    deps, missing = elf_depends(root, lib_map, name)
    if name in PACKAGES:
        _stage, _short, extra, _long = PACKAGES[name]
        deps.update(extra)
    if name in QML_PKGS:
        deps.update(qt_deps)
    if name == "cutefish-core":
        deps.update(["seatd", "accountsservice", "polkitd"])
    if name == "cutefish-compositor":
        deps.update(["seatd", "libseat1", "libinput10"])
    deps = {d for d in deps if d and d != name}
    dep_line = ", ".join(sorted(deps)) or "libc6"
    debian = os.path.join(root, "DEBIAN")
    os.makedirs(debian)
    short, long_desc = PACKAGES[name][1], PACKAGES[name][3]
    with open(os.path.join(debian, "control"), "w") as fh:
        fh.write(
            f"Package: {name}\n"
            f"Version: {version}\n"
            f"Architecture: amd64\n"
            f"Maintainer: {MAINTAINER}\n"
            f"Installed-Size: {dir_size_kib(root)}\n"
            f"Depends: {dep_line}\n"
            f"Section: x11\n"
            f"Priority: optional\n"
            f"Description: {short}\n {long_desc}\n"
        )
    for script, mode, content in [
        ("postinst", 0o755, "#!/bin/sh\nset -e\n"
         "if command -v ldconfig >/dev/null 2>&1; then ldconfig; fi\n"
         "if command -v gtk-update-icon-cache >/dev/null 2>&1 && [ -d /usr/share/icons/Cutefish ]; then\n"
         "  gtk-update-icon-cache -q -t -f /usr/share/icons/Cutefish || true\nfi\n"
         "if command -v update-desktop-database >/dev/null 2>&1 && [ -d /usr/share/applications ]; then\n"
         "  update-desktop-database -q /usr/share/applications || true\nfi\n"
         "exit 0\n"),
        ("postrm", 0o755, "#!/bin/sh\nset -e\n"
         "if command -v ldconfig >/dev/null 2>&1; then ldconfig; fi\n"
         "exit 0\n"),
    ]:
        p = os.path.join(debian, script)
        with open(p, "w") as fh:
            fh.write(content)
        os.chmod(p, mode)
    deb_name = f"{name}_{version}_amd64.deb"
    deb_path = os.path.join(out_dir, deb_name)
    subprocess.run(["dpkg-deb", "--build", "--root-owner-group", root, deb_path],
                   check=True, capture_output=True, text=True)
    shutil.rmtree(root)
    if missing:
        print(f"  warning: {name}: libraries not found: {sorted(missing)}")
    return deb_path, dep_line


def build_metapackage(name, short, long_desc, depends, out_dir, version):
    root = os.path.join(out_dir, "work", name)
    if os.path.exists(root):
        shutil.rmtree(root)
    os.makedirs(os.path.join(root, "DEBIAN"))
    with open(os.path.join(root, "DEBIAN", "control"), "w") as fh:
        fh.write(
            f"Package: {name}\n"
            f"Version: {version}\n"
            f"Architecture: amd64\n"
            f"Maintainer: {MAINTAINER}\n"
            f"Installed-Size: 1\n"
            f"Depends: {', '.join(sorted(depends))}\n"
            f"Section: x11\n"
            f"Priority: optional\n"
            f"Description: {short}\n {long_desc}\n"
        )
    deb_path = os.path.join(out_dir, f"{name}_{version}_amd64.deb")
    subprocess.run(["dpkg-deb", "--build", "--root-owner-group", root, deb_path],
                   check=True, capture_output=True, text=True)
    shutil.rmtree(root)
    return deb_path


def write_index(out_dir, version):
    """Write Packages and SHA256SUMS for the built .deb files."""
    entries = []
    sums = []
    for name in sorted(os.listdir(out_dir)):
        if not name.endswith(".deb"):
            continue
        path = os.path.join(out_dir, name)
        with open(path, "rb") as fh:
            data = fh.read()
        sums.append(f"{hashlib.sha256(data).hexdigest()}  {name}")
        control = subprocess.run(["dpkg-deb", "-f", path], capture_output=True, text=True, check=True).stdout
        entries.append(
            control.rstrip() + "\n"
            f"Filename: {name}\n"
            f"Size: {len(data)}\n"
            f"MD5sum: {hashlib.md5(data).hexdigest()}\n"
            f"SHA256: {hashlib.sha256(data).hexdigest()}\n"
        )
    with open(os.path.join(out_dir, "Packages"), "w") as fh:
        fh.write("\n".join(entries))
    with open(os.path.join(out_dir, "SHA256SUMS"), "w") as fh:
        fh.write("\n".join(sums) + "\n")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--stage", default="/home/berk/cf/stage")
    parser.add_argument("--out", default="/home/berk/cf/debs")
    parser.add_argument("--version", default=VERSION)
    parser.add_argument("--only", default="", help="comma-separated package names")
    args = parser.parse_args()

    os.makedirs(args.out, exist_ok=True)
    stage = os.path.abspath(args.stage)
    out = os.path.abspath(args.out)
    lib_map = collect_lib_map(stage)
    qt_deps = [p for p in QT_COMMON if package_available(p)]
    dropped = [p for p in QT_COMMON if p not in qt_deps]
    if dropped:
        print("QML packages not in Debian 13 (skipped):", ", ".join(dropped))
    only = {p.strip() for p in args.only.split(",") if p.strip()}
    built = []
    for name, (stage_sub, short, extra, long_desc) in PACKAGES.items():
        if only and name not in only:
            continue
        sdir = os.path.join(stage, stage_sub)
        if not os.path.isdir(sdir):
            print(f"skip {name}: no stage dir {sdir}")
            continue
        deb, dep_line = build_package(name, sdir, out, lib_map, args.version, qt_deps)
        built.append(name)
        print(f"built {os.path.basename(deb)} ({os.path.getsize(deb)//1024} KiB)")
        print(f"  depends: {dep_line}")
    if not only:
        have = set(built)
        full = [p for p in META_FULL if p in have]
        minimal = [p for p in META_MINIMAL if p in have]
        if full:
            build_metapackage("cutefish-desktop", "Cuterfish desktop for Debian 13",
                              "Installs the full Cutefish 1.0 desktop with the Cuterfish overlay using the pre-built Debian 13 packages.",
                              full + [d for d in SESSION_DEPS if package_available(d)],
                              out, args.version)
        if minimal:
            build_metapackage("cutefish-desktop-minimal", "Cuterfish desktop, core packages, for Debian 13",
                              "Installs the core Cutefish 1.0 desktop with the Cuterfish overlay using the pre-built Debian 13 packages.",
                              minimal + [d for d in SESSION_DEPS if package_available(d)],
                              out, args.version)
    write_index(out, args.version)
    print("Packages and SHA256SUMS written to", out)


if __name__ == "__main__":
    sys.exit(main())
