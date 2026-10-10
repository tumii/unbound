# Windows-only code never compiled or run

Area: build/hygiene
Where: socket_windows.cpp, net port mapping (miniupnpc), //dist:unbound_windows_zip, tools/windows/*.ps1

Never compiled/run: the Windows arms (`SIO_UDP_CONNRESET`, `GetAdaptersAddresses`, `iphlpapi` linkopt, include order in `socket_windows.cpp`); miniupnpc's Windows `select()` arm and `WSAStartup` path; `build:windows --features=static_link_msvcrt` with clang-cl against mp-units, imgui, miniupnpc and the prebuilt SDL3 import lib; that `pkg_files` packages only the `.exe` (`include_runfiles = False`); `build.ps1 -Package`; the PowerShell scripts (`pwsh` is not on the Linux box). Do the first Windows compile and run and fix what breaks.
