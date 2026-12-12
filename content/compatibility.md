# Compatibility

The Windows 11 build targets x64 PCs. Testing on clean installations is still underway. ARM64 and x86 are outside the current test scope. See [First run](getting-started.html) for the required software.

## Desktop features

| Area | Expected behavior and limits |
| --- | --- |
| SLATE themes | Dark and light v1 themes, branded button alternatives and bundled wallpapers. The taskbar starts at the top and the optional dock is at the bottom. |
| Older LiteStep themes | Recreate the design in v1. See [Port an older theme](porting.html). |
| Theme versus decorations | Desktop themes and window-decoration styles are separate contracts. SLATE and EMBER use the same decoration adapters; theme files do not add support for an unknown application. |
| Notepad decorations | Packaged Windows Notepad with a recognized tab/header layout. One supported application window per process. Save work and restart the app process after a style change or completed detach. |
| Explorer decorations | Recognized tabbed folder windows in a separate folder process. Explorer owning the Windows shell stays native. Separate UI threads can support separate windows; ambiguous/shared-thread windows stay native. |
| Other apps | Native appearance. The experimental standard-window adapter is not part of automatic decoration support. Elevated or inaccessible processes are not forcibly themed. |
| Decoration startup | A native first frame can still appear while the app creates its header. Unknown layouts remain native; a Windows app update may change compatibility. |
| Tab behavior | Tabs, new-tab button, caption controls and drag/resize must remain usable. Use Decoration status for the reason a window stayed native. |
| Workspaces | Uses native Windows desktops with LiteStep workspace profiles. A taskbar icon opens the native desktop list. Test menu ownership, per-desktop backgrounds and icon positions separately. |
| Notifications and capture | Windows integration remains dependent on installed Windows components. Capture hands images to Snipping Tool; not a replacement image editor. |
| Taskbar volume | Separate speaker beside notifications. The popup controls volume/mute; output selection and mixer links open Windows Settings. |
| Media | Volume controls target system audio. Playback depends on the player and its supported control path; a working volume control does not prove next/previous support. |
| Remote sessions | macOS RDP clients can intercept Windows-key shortcuts. Test menu actions as well as keys; record which RDP client and session were used. |
| Fullscreen / monitors | Verify borderless and exclusive fullscreen, multiple monitors, mixed DPI, wake and reconnect on the target PC. Results may vary by display and graphics driver. |

The framework does not patch Windows system files. Decorations use adapters
inside supported application processes and must detach cleanly. This is more
than setting title-bar colors, and it is not a universal WindowBlinds replacement.


