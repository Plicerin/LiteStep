# Bring an older design to v1

Keep the old theme as a visual reference. Start a new theme in the [editor](create-a-theme.html) and give it a unique ID. Older archives cannot be installed as v1 packages unchanged.

## Match the layout first

1. Pick the bar edge and height. Use logical `dip` units so the same design scales across displays.
2. Match the font, button width, spacing and icon size. Check long app titles on a narrow display.
3. Match the palette for idle, active, hover and attention states. Compare the taskbar, menu and clock together.
4. Use **Brand** for a text wordmark or **Metal** for a [set of three button images](examples.html#button-states). Include artwork you have permission to share.
5. Use **Check theme**, export the ZIP and try importing it in a separate test copy.

## Leave behavior to the desktop

Omit old DLLs, scripts, bang commands, LSBox layouts and LoadModule or NetLoadModule lines. The shared runtime supplies the menu, tray, clock, media controls and workspace selector.

The v1 format describes a single full-width taskbar with opaque colors. Floating panels, custom menu trees, animated labels and arbitrary module extensions have no direct equivalent. Mention these differences when sharing a port. [Window decorations](decorations.html) and the Rainmeter dock have separate settings.
