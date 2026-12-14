# Try LiteStep and return to Windows

[Download Beta 1 for Windows 11 x64](https://github.com/Plicerin/LiteStep/releases/download/v0.25.0-beta.1/LiteStep-0.25.0-beta.1-win-x64.zip) or [read the release notes and check the SHA-256](https://github.com/Plicerin/LiteStep/releases/tag/v0.25.0-beta.1). This unsigned build is for testing. Save your work and try a spare account or VM first. If you have only the theme kit, start with [the text editor example](create-a-theme.html#prefer-a-text-editor).

## Before you start

Use Windows 11 x64 with PowerShell 7 in its usual `Program Files/PowerShell/7` location and the Microsoft Visual C++ v14 x64 Redistributable. Windows PowerShell 5.1 alone won’t run the launcher tools. Rainmeter is optional.

1. Extract the whole desktop package into a new writable folder with a short path. Keep any existing installation separate.
2. Open **LiteStep-Launcher.exe**. Opening the launcher leaves the Windows desktop running.
3. Under **Desktop → Setup choices**, choose **Preview**, set decorations to **Off** and leave the dock disabled. Save your choices. Leave automatic startup off for your first test.
4. Choose **Start desktop preview**. Try opening the menu, switching apps, and using the tray and clock. Explorer stays running.
5. Choose **Desktop → Return to Windows** to end the preview.

## Try the full desktop

Save your work first. Choose **Full desktop** and then **Start desktop**. LiteStep takes over from the Explorer shell for this session. You can still open File Explorer to browse files.

Keep the launcher available. **Return to Windows** restores Explorer. Closing the launcher alone leaves the session running. Read [Recovery](recovery.html) before enabling sign-in startup.

## Find your way around

- **LiteStep button** opens Programs, recent apps, places and tools. Choose Session at the bottom to see session actions.
- **Workspaces** is the icon to the left of the speaker. Pick a desktop with the mouse or use the arrow keys and Enter. Escape closes the list.
- **Volume** adjusts system audio. Right-click for output selection and mixer options.
- **Notifications** opens the Windows notification panel.
- **Windows Settings** controls the background. A workspace with its own background can override the Windows choice.

## Make it yours

Open **Settings → Preview / edit theme** for SLATE light and dark, button designs and the [theme editor](create-a-theme.html). The bar can sit at the top or bottom.

On **Modules**, enable **GlassMetrics** to see total system usage. To add the glass dock, install Rainmeter separately and use **Install / update dock** before enabling it. For window frames, pick SLATE or EMBER and select [supported apps](compatibility.html).
