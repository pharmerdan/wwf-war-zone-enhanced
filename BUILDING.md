# Building on Windows

Install Git, Python 3.11 or newer, the RetroPorting Toolchain v1.0.14, and a Vulkan
SDK providing headers and glslc. The build uses the MinGW toolchain and SDL3.

From this repository, first run:

```powershell
python scripts/bootstrap_dependencies.py
```

This downloads pinned upstream sources and applies the published patches. It
does not download a game disc. The dependency directories are ignored by this
repository. Bootstrap refuses to overwrite existing dependency directories.

Then set the paths for your machine and generate locally from your own disc:

```powershell
$env:PSXRECOMP_TOOLCHAIN_DIR = 'C:/RecompDev/Toolchain'
$env:VULKAN_SDK = 'C:/VulkanSDK/your-version'
$env:PYTHONUTF8 = '1'
$cue = 'D:/YourDisc/WWF War Zone (USA) (Rev 1).cue'
python psxrecomp/psxrecomp_cli.py ensure-emitters --project-root . --no-download
python psxrecomp/psxrecomp_cli.py generate --config game.toml --project-root . --disc $cue
python psxrecomp/psxrecomp_cli.py rebuild --config game.toml --project-root . --build-dir build-local --no-pgo --cmake-extra=-DPSX_ENABLE_VULKAN=ON
```

The native combat timing research is not required for this build. The checked-in
component tests can run without a disc:

```sh
c++ -std=c++17 -O2 -Isrc tests/gameshark_test.cpp src/gameshark.cpp src/cheat_profiles.cpp src/war_zone_cheats.cpp -o cheats-tests
./cheats-tests
```

The preview download contains the already-tested executable. Its build manifest
records its exact hash and original local source revisions. It is an existing
Release configuration, not a fresh run of the framework's production-channel
builder. Future production releases should use scripts/package_release.sh and
its clean-source, channel, licensing and payload checks after qualifying the build.
