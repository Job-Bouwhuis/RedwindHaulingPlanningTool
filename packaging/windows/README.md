# Windows setup

From a PowerShell window opened in the project folder, run:

```powershell
powershell -ExecutionPolicy Bypass -File .\setup-windows.ps1
```

The setup script installs the Visual Studio 2022 C++ build tools, CMake, Python, and Qt 6.8.0 if they are missing. It then builds a Release version, copies the required Qt and Microsoft runtime files next to the executable, and adds a **Redwind Contract Planner** Start Menu shortcut. The installed app is placed in `%LOCALAPPDATA%\Programs\RedwindContractPlanner`.

The first setup downloads several development components and may request administrator permission for Visual Studio Build Tools. Later runs reuse the cached Qt SDK and build tools. Windows itself is the required environment for this script; Linux does not cross-build this package.
