# LiteStep for Windows 11 x64 | 0.25.0 Beta 1

[Download the Windows beta](https://github.com/Plicerin/LiteStep/releases/tag/v0.25.0-beta.1) and start with START-HERE.md in the Windows ZIP. The GitHub source downloads contain development files.

## LiteStep core and LSAPI

This source snapshot includes the Windows 11 changes to LiteStep and LSAPI as built December 10, 2026. The changes include shell startup and lifecycle handling, desktop and window handling, module integration and x64 build settings. The [original license](docs/license.txt) and source-file notices apply. The core and LSAPI are GPL version 2 or later.

Use a short writable path on Windows, Visual Studio 2022 with Desktop development with C++, MSVC v143 and the Windows SDK. Run the following from Developer PowerShell for VS 2022 in this directory.

~~~powershell
$root = (Get-Location).Path
MSBuild.exe .\litestep.sln /t:Build /m:1 /nr:false /p:Configuration=Release /p:Platform=x64 "/p:SolutionDir=$root/" "/p:ForceImportAfterCppTargets=$root/ReleasePolicy.props" /p:MultiProcessorCompilation=false
~~~

The core outputs appear in bin/Release_x64. litestep.exe goes in the distribution root. lsapi.dll goes in both the root and desktop-menu-preview. The build also produces lsapi.lib. Keep the original download intact and work in a separate folder. Local rebuilds produce new hashes and require fresh integrity manifests. The launcher scripts in the Windows ZIP control installation and session startup.

## Additional sources in the beta tag

The tag also includes selected launcher, session, host and decoration sources, including the GlassMetrics module bridge. The separate GlassMetrics desktop application is supplied as a binary. Use the runtime archive for the artwork, skin and compiled components. This source snapshot is not a one-command rebuild of every third-party module.

The nModules Rewrite sources include changes to the taskbar. The five versioned DLLs use scripts/build-legacy-five.ps1 with a checkout of [upstream nModules](https://github.com/alur/nModules) containing d6f46d74691efd15372f97b9d8cf1279c8f5fbbf, the generated LSAPI import library and a fresh build directory. This build excludes legacy JavaScript. Rebuilding the host also requires updated pins for the resulting modules and the matching compatibility DLLs.

See LICENSES for the nModules MIT license, Microsoft Fluent icon attribution and the project MIT and CC0 scope. These apply to their respective components.
