# A first look at LiteStep for Windows 11

*December 12, 2026*

LiteStep started with a simple idea. You should be able to decide how your desktop works, right down to the menu that opens your programs. We’re bringing that idea to Windows 11, starting with a new default theme called SLATE.

![The dark SLATE desktop with the menu open, a tabbed Explorer window, the dock and three system monitors](assets/slate.png)

*This development view was edited for privacy. GlassMetrics shows total usage across the computer, including other applications.*

## A familiar desktop with different priorities

We put the taskbar at the top to make room for a glass dock along the bottom. Open the LiteStep menu and Programs comes first. Recently used apps sits just below it, and Session is the last stop when you’re ready to leave. You can switch Windows desktops, change audio outputs and open notifications beside the clock.

The dock is an optional Rainmeter skin. GlassMetrics adds CPU, memory and disk panels. For supported versions of File Explorer and Notepad, you can choose SLATE or EMBER window decorations and keep the apps’ own tabs.

## What changed under the surface

The Windows 11 build uses native 64-bit components. We moved common behavior into shared modules so a theme author can change a button, a palette or the layout without having to rebuild the volume control or the workspace switcher.

You can already [read the theme guide](create-a-theme.html) and [download the author kit](downloads/LiteStep-Theme-Kit-v1.zip). Start with Harbor if you want to see how a few lines of text change the entire bar.

## When can I try it?

**December 14 update** · [Beta 1 is available for Windows 11 x64](https://github.com/Plicerin/LiteStep/releases/tag/v0.25.0-beta.1). We’d love to hear how it runs on your hardware. The [first-run guide](getting-started.html) walks you through previewing LiteStep while Explorer stays running and returning to Windows.
