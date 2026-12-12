# Return to Windows and recover

For a responsive session, open the regular LiteStep launcher and choose
**Desktop > Return to Windows**. Closing the launcher alone does not stop LiteStep.

If the desktop is unresponsive:

1. Try **Ctrl+Alt+Shift+F12**, the session's emergency return shortcut.
2. If that does not work, press **Ctrl+Shift+Esc**, choose **Run new task** in
   Task Manager, and enter `explorer.exe` to restore the Windows shell.
3. Keep the logs. From the launcher, export diagnostics on Support and review
   the archive before sharing it. Restoring Explorer does not repair LiteStep.

Do not repeatedly start another shell or decoration controller over a failed
one. Use Return to Windows and **Stop and restore all** for decorations. If
cleanup remains pending, save work and close the affected supported app normally and
do not delete a loaded adapter DLL or force-close unsaved documents.

## Restore a build or settings backup

For an update installed through the launcher, **Updates > Restore previous
build** uses the saved rollback. **Recover interrupted update** uses the binary
transaction journal. A fresh extracted copy has no previous-build rollback yet.

For an interrupted settings restore, use **Settings > Settings backup / restore >
Recover interrupted restore**, with the desktop and automatic decorations stopped.
This is separate from binary rollback. Backups do not contain your applications,
wallpaper files, desktop documents or Windows startup shortcut.

## Bypass sign-in startup

Sign-in startup is opt-in. Hold Shift at sign-in to bypass the launcher's automatic
start. Once back in Windows, clear **Start the selected mode when I sign in**
and save the startup choice. The normal launcher workflow does not change the
Winlogon shell registry setting. Do not use historical shell-registration tools
with this build.


