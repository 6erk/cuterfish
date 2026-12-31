/*
 * Cuterfish website media manifest.
 *
 * Every path is relative to this `screenshots/` folder. A feature maps to a
 * list of screenshots and recordings in the order its carousel shows them.
 *
 *   "spotlight": ["spotlight/spotlight-showcase.mp4"]
 *
 * Recordings use the object form with an optional poster frame:
 *
 *   { "src": "drop/notification-drag-drop.mp4",
 *     "caption": "Drag a screenshot from its notification into Drop" }
 *
 * `.mp4` and `.webm` entries are played as muted looping videos inside the
 * carousel (with sound and controls in the full-screen viewer). A feature
 * with an empty list shows a clean placeholder instead of a broken image.
 * `drop/drop-icon.png` is the Drop app icon, not a carousel item.
 */
window.CUTERFISH_SCREENSHOTS = {
  "menu-bar": [
    {
      "src": "menu-bar/settings-menu-bar.mp4",
      "caption": "Settings → Menu Bar: glass, size, floating style and per-item visibility."
    },
    {
      "src": "menu-bar/return-menu-bar.mp4",
      "caption": "The floating glass menu bar over the desktop, back when you need it."
    },
    {
      "src": "menu-bar/edit-control-center.mp4",
      "caption": "Editing Control Center: choose widgets, order and visibility."
    },
    {
      "src": "menu-bar/control-center.png",
      "caption": "Control Center with glass widgets for Wi-Fi, Bluetooth, sound, display and media."
    },
    {
      "src": "menu-bar/notification-center.png",
      "caption": "Notification Center with the desktop calendar and a cached screenshot preview."
    }
  ],
  "control-center": [
    {
      "src": "menu-bar/control-center.png",
      "caption": "Control Center: Wi-Fi, Bluetooth, sound, display, media, battery and quick toggles in one glass panel."
    },
    {
      "src": "menu-bar/edit-control-center.mp4",
      "caption": "Reorder, hide and bring back Control Center widgets."
    },
    {
      "src": "menu-bar/music-tile-return.mp4",
      "caption": "The square music tile: cover art grows with the tile and the player controls follow."
    }
  ],
  "overview": [
    {
      "src": "overview/swap-workspace.png",
      "caption": "Switch workspaces with Super+Left and Super+Right."
    },
    {
      "src": "overview/overview-close.mp4",
      "caption": "Open the overview to see all windows and workspaces, then close it."
    }
  ],
  "tiling": [
    {
      "src": "tiling/tiling-showcase.mp4",
      "poster": "tiling/tiling-showcase.poster.jpg",
      "caption": "Tiling window management: windows fill their tiles without cut-off content."
    }
  ],
  "dock": [],
  "launchpad": [
    {
      "src": "launchpad/bulk-delete-showcase.mp4",
      "caption": "Launchpad: remove several apps at once."
    }
  ],
  "app-removal-helper": [],
  "notifications": [
    {
      "src": "drop/notification-drag-drop.mp4",
      "caption": "Drag a screenshot straight from its notification banner into Drop to send it."
    },
    {
      "src": "menu-bar/notification-center.png",
      "caption": "Notification Center keeps history and cached images, with Clear all and Do Not Disturb."
    }
  ],
  "spotlight": [
    {
      "src": "spotlight/spotlight-showcase.mp4",
      "caption": "Spotlight search in action."
    }
  ],
  "glass-theme": [],
  "firefox-glass": [
    {
      "src": "firefox-glass/firefox-glass-preview.png",
      "caption": "Firefox with the Cuterfish glass look."
    }
  ],
  "cursors": [
    {
      "src": "cursors/cursors.png",
      "caption": "The bundled MacOS-Like cursor set, Dark and Light."
    },
    {
      "src": "cursors/emojis.png",
      "caption": "Apple Color Emoji in apps."
    }
  ],
  "login": [
    {
      "src": "login-manager/login-theme.png",
      "caption": "The Cutefish login screen: Liquid Glass clock, account picture, glass password pill and power chips."
    }
  ],
  "login-manager": [
    {
      "src": "login-manager/settings-login-manager.png",
      "caption": "Settings → Login Manager with a live 1:1 preview of the login screen."
    },
    {
      "src": "login-manager/login-theme.png",
      "caption": "The real login screen the preview matches: liquid glass clock, wallpaper and power chips."
    }
  ],
  "file-manager": [
    {
      "src": "file-manager/gtk-files-picker.png",
      "caption": "The file picker in the Cutefish look with the cards view."
    },
    {
      "src": "drop/file-manager-drop.mp4",
      "caption": "Right-click files in Files and choose Send via Drop."
    }
  ],
  "desktop-apps": [
    {
      "src": "settings/settings-users.png",
      "caption": "Settings → Users: account picture picker with the bundled Cutefish avatars."
    }
  ],
  "aeri": [
    {
      "src": "aeri/aeri-home.png",
      "caption": "Aeri home with the glowing glass sidebar, mood filters and cover shelves."
    },
    {
      "src": "aeri/aeri-rail.png",
      "caption": "Aeri in rail mode: the sidebar collapses to icons and the content takes the space."
    }
  ],
  "drop": [
    {
      "src": "drop/drop-send.png",
      "caption": "Drop Send: pick files and nearby devices on the local network."
    },
    {
      "src": "drop/drop-receive-dark.png",
      "caption": "Drop Receive in the dark look, with the round orbit-ring logo."
    },
    {
      "src": "drop/drop-receive-light.png",
      "caption": "Drop Receive in the light look, matching Cutefish themes."
    },
    {
      "src": "drop/notification-drag-drop.mp4",
      "caption": "Drag a screenshot from its notification banner straight into Drop."
    }
  ],
  "update-guard": []
};

/*
 * Recordings shown in the "In motion" gallery. Each tab plays one short
 * recording; the first is the notification banner drag into Drop.
 */
window.CUTERFISH_RECORDINGS = [
  {
    "tab": "Notifications → Drop",
    "src": "drop/notification-drag-drop.mp4",
    "caption": "Drag a cached screenshot from its notification banner straight into Drop."
  },
  {
    "tab": "Files → Drop",
    "src": "drop/file-manager-drop.mp4",
    "caption": "Send files from the Files context menu with Send via Drop."
  },
  {
    "tab": "Control Center",
    "src": "menu-bar/edit-control-center.mp4",
    "caption": "Edit Control Center: reorder widgets and choose what stays visible."
  },
  {
    "tab": "Music tile",
    "src": "menu-bar/music-tile-return.mp4",
    "caption": "The square music tile grows its cover art and returns to Control Center."
  },
  {
    "tab": "Menu bar",
    "src": "menu-bar/settings-menu-bar.mp4",
    "caption": "Settings → Menu Bar: glass, size, floating style and per-item visibility."
  },
  {
    "tab": "Menu bar return",
    "src": "menu-bar/return-menu-bar.mp4",
    "caption": "The floating glass menu bar comes back over the desktop."
  },
  {
    "tab": "Overview",
    "src": "overview/overview-close.mp4",
    "caption": "Open the overview, see every workspace and close it again."
  },
  {
    "tab": "Tiling",
    "src": "tiling/tiling-showcase.mp4",
    "poster": "tiling/tiling-showcase.poster.jpg",
    "caption": "Tiling window management: windows fit their tiles."
  },
  {
    "tab": "Spotlight",
    "src": "spotlight/spotlight-showcase.mp4",
    "caption": "Spotlight search in action."
  },
  {
    "tab": "Launchpad",
    "src": "launchpad/bulk-delete-showcase.mp4",
    "caption": "Launchpad: remove several apps in one step."
  }
];
