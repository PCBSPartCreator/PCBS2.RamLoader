<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/RamLoader_Logo_Dark.png">
  <img src="assets/RamLoader_Logo_Light.png" alt="PCBS2.RamLoader Logo" width="560">
</picture>

<br><br>

[![Version](https://img.shields.io/badge/version-1.0.0-blue.svg)](https://github.com/PCBSPartCreator/PCBS2.RamLoader/releases)
[![License](https://img.shields.io/badge/license-MIT-green.svg)](https://github.com/PCBSPartCreator/PCBS2.RamLoader/blob/main/LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-lightgrey.svg)](https://github.com/PCBSPartCreator/PCBS2.RamLoader/blob/main)
[![Game](https://img.shields.io/badge/game-PC%20Building%20Simulator%202-orange.svg)](https://www.pcbuildingsim.com/)
[![Loader](https://img.shields.io/badge/loader-PCBS2.XPL-8A2BE2.svg)](https://github.com/PCBSPartCreator/PCBS2.XPL)
[![C++](https://img.shields.io/badge/C%2B%2B-14-00599C.svg?logo=cplusplus)](https://github.com/PCBSPartCreator/PCBS2.RamLoader/blob/main)

A [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL) addon that adds custom RAM generations to PC Building Simulator 2.

Define a RAM type with an ID, a name, a voltage range and its clock steps in one `.ini` file, and the game treats it like DDR4 or DDR5: parts can use it, it has a proper name in the shop and inventory filters, and the BIOS and RamWizz work with its own frequencies. This makes it possible to ship retro builds with DDR1 / DDR2 memory, or fictional future generations, as fully buildable parts.

[✨ Features](#-features) • [🔧 Requirements](#-requirements) • [📦 Installation](#-installation) • [⚙️ Configuration](#️-configuration) • [🛠 Building from Source](#-building-from-source) • [🔬 How It Works](#-how-it-works)  
[📖 Usage Notes](#-usage-notes) • [🐛 Troubleshooting](#-troubleshooting) • [© Credits](#-credits)

</div>

## ✨ Features

✅ **Custom RAM generations**:  
Not limited to DDR1 / DDR2 - any name works. Each type gets its own ID, voltage range and clock steps.

✅ **Proper names everywhere**:  
Custom types show their name in part details and in the shop and inventory filters instead of a raw number.

✅ **DDR3 made usable**:  
The game declares DDR3 but never supports it. One switch, `EnableDDR3`, adds CPU, BIOS and RamWizz support with fixed DDR3 values, while the name and saves keep the game's own value.

✅ **CPU memory support**:  
Every CPU accepts custom RAM types as it is, without changes to its part file, and the default memory speed follows the configured clock steps.

✅ **BIOS integration**:  
XMP picks the right clock from your steps, timings are recalculated with the game's own formula, and the voltage requirement scales between the stick's rated and maximum voltage.

✅ **RamWizz support**:  
The career-mode RamWizz tool offers the configured frequencies. Each stick only lists the clocks of its own RAM type, in ascending order, while DDR4 and DDR5 keep the game's own list.

✅ **One simple config**:  
A single `PCBS2.RamLoader.ini` with one section per RAM type. Mistakes are reported in the log with the section and key that caused them.

✅ **No loader of its own**:  
Runs as a native PCBS2.XPL addon and shares the loader's hook engine.

✅ **Version-safe hooking**:  
Game classes, methods and fields are resolved by name at runtime, not by fixed offsets, so it survives most game updates.

✅ **Light on frame time**:  
Setup runs once at startup. There is no per-frame work at all.

✅ **No runtime dependencies**:  
Built with a statically linked runtime, so no Visual C++ Redistributable is needed.

## 🔧 Requirements

- **Game**: [PC Building Simulator 2](https://store.epicgames.com/p/pc-building-simulator-2)
- **Loader**: [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL) 1.0.6 or newer, installed and working
- **Recommended**: [PCBS2 Part Creator](https://www.nexusmods.com/pcbuildingsimulator2/mods/102) to create the parts - RamLoader works best with parts made there
- **OS**: Windows 10 / 11 (x64)
- **Runtime**: none, no Visual C++ Redistributable required

## 📦 Installation

### Step 1: Install PCBS2.XPL

RamLoader is a PCBS2.XPL addon, so the loader has to be installed first. Follow the [PCBS2.XPL installation steps](https://github.com/PCBSPartCreator/PCBS2.XPL#-installation).  
In short, place its `version.dll` next to `PCBS2.exe` and launch the game once so it creates the `addons/` folder.

### Step 2: Install the addon

1. Download the latest release.
2. Copy the DLL into its own folder inside `addons`, for example:
   ```
   ...\PCBuildingSimulator2\addons\PCBS2.RamLoader\PCBS2.RamLoader.dll
   ```
   The folder name is up to you. The addon keeps its config and log next to its own DLL, wherever that is.
3. Launch the game once. The addon creates `PCBS2.RamLoader.ini` with DDR1 and DDR2 as examples, plus `PCBS2.RamLoader.log`, in that folder.

### Step 3: Define your RAM types

Open `PCBS2.RamLoader.ini`, adjust the examples or add your own sections (see [Configuration](#️-configuration)). Restart the game to apply changes.

### Verification

The addon writes `PCBS2.RamLoader.log` next to its DLL. A healthy run looks like this:

```
========================================
PCBS2.RamLoader v1.0.0 - Custom RAM Type Loader
========================================
[+] Config loaded: 2 RAM type(s) enabled
[+] RAM types registered: DDR1 (100), DDR2 (101)
[+] Hooks attached: 9
[+] Ready
[+] RAM voltage limit raised from 2.000 to 3.000
[+] RamWizz: added 14 frequency entries
[*] Shutting down
```

The last two lines only appear once you have used the BIOS and RamWizz in game.

## ⚙️ Configuration

Everything lives in one file, `PCBS2.RamLoader.ini`, created automatically on first launch. An existing file is never overwritten, so your edits are safe across updates.

### [General]

```ini
[General]
EnableRamLoader=true     ; master switch for the whole addon
Debug=false              ; extra log lines and diagnostics
RaiseVoltageLimit=true   ; raise the BIOS RAM voltage cap to the highest VoltageMax
EnableDDR3=false         ; support for the game's unused DDR3 type, see below
```

### [RamType.\<Name\>]

One section per RAM type. These are the defaults the addon creates:

```ini
[RamType.DDR1]
Enabled=true
Id=100
DisplayName=DDR1
VoltageStandard=2.5
VoltageMax=3.0
FrequencySteps=200,266,333,400,433,466,500,533,600

[RamType.DDR2]
Enabled=true
Id=101
DisplayName=DDR2
VoltageStandard=1.8
VoltageMax=2.3
FrequencySteps=400,533,667,800,1066,1150,1200
```

| Key               | Meaning                                                                                                   |
| ----------------- | --------------------------------------------------------------------------------------------------------- |
| `Enabled`         | `true` / `false`, default `true`. Turns this type off without deleting the section.                     |
| `Id`              | A number from **100 to 999**, unique per type. Values below 100 belong to the game's built-in types.      |
| `DisplayName`     | The name used in part files and shown in game. Defaults to the name after `RamType.`.                     |
| `VoltageStandard` | The stock voltage, e.g. `2.5`. Used for sticks that have no voltage of their own.                         |
| `VoltageMax`      | The highest voltage. Raises the BIOS voltage cap and is used for sticks without a max voltage of their own. Must not be below `VoltageStandard`. |
| `FrequencySteps`  | Comma-separated clock steps offered by the BIOS and RamWizz. Duplicates are removed, order does not matter. |

**DisplayName rules**: plain ASCII, at most 47 characters, unique, and it must not match `DDR3`, `DDR4` or `DDR5` (case is ignored). A type that breaks one of these rules is skipped with a warning, because it would otherwise take over every stock part of that type.

### DDR3

DDR3 is a special case. The game has it as a built-in type with its own name, but no stock parts and no CPU, BIOS or RamWizz support. `EnableDDR3=true` in `[General]` adds that support to the existing type instead of creating a new one:

- Part files simply use `DDR3`, and saves keep the game's own value.
- The values are fixed so every DDR3 part behaves the same:

| Setting          | Value                                                    |
| ---------------- | -------------------------------------------------------- |
| Standard voltage | 1.50 V                                                   |
| Maximum voltage  | 1.65 V                                                   |
| Clock steps      | 800, 1066, 1333, 1600, 1866, 2133, 2400, 2666, 2933, 3200 |

A `[RamType.DDR3]` section is not allowed and is skipped with a hint to use `EnableDDR3`.

Section names, keys and `true` / `false` values are case-insensitive. Comments start with `;` or `#`. The file must be saved as UTF-8; UTF-16 files are rejected with a clear log message.

## 🛠 Building from Source

### Requirements

- **[Visual Studio](https://visualstudio.microsoft.com/de/downloads/)** with the *Desktop development with C++* workload
- **[Windows SDK 10](https://learn.microsoft.com/de-de/windows/apps/windows-sdk/downloads)**
- **C++ 14 or newer**

### Steps

1. Clone the repository.
2. Open the project in Visual Studio. It uses the v145 toolset; if your Visual Studio has a different one, retarget the project when asked.
3. Set the configuration to **Release / x64**.
4. Build. The output is `PCBS2.RamLoader.dll`.

No third-party libraries are vendored and there is **no MinHook dependency**. All hooking goes through PCBS2.XPL's hook service, found at runtime with `XPL_ResolveApi` from `xpl_api.h`, so there is no import library to link against. The project ships a copy of `xpl_api.h`; take the current one from the [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL) repository when the loader's API changes. The release build links the C runtime statically and needs no Visual C++ Redistributable. The project targets x64 only, matching the game's 64-bit IL2CPP build.

### Project Layout

| File                   | Purpose                                                                         |
| ---------------------- | ------------------------------------------------------------------------------- |
| `XplExports.cpp`       | XPL exports (`XPL_GetName` / `GetVersion` / `Initialize` / `Shutdown`) and the startup sequence |
| `Config.*`             | `PCBS2.RamLoader.ini` parsing, validation and default generation               |
| `Paths.*`              | Addon folder and file paths, taken from the DLL's own location                 |
| `Log.*`                | Win32-backed logger                                                            |
| `Util.*`               | Small string, number and list helpers without the STL                          |
| `Il2Cpp.*`             | IL2CPP runtime access and class / method / field lookup                        |
| `Il2CppLayout.h`       | The few fixed IL2CPP object header offsets, checked at compile time            |
| `RamTypeRegistry.*`    | Registered RAM types, their UI names and the lookups the hooks use             |
| `PartDataHooks.*`      | RAM type names in part files and the CPU memory profile for custom types       |
| `TypeNameHooks.*`      | Names for custom types in the UI and the shop / inventory filters              |
| `BiosHooks.*`          | XMP clock, timings, voltage requirement and the BIOS voltage cap               |
| `RamWizzHook.*`        | Custom frequencies in the career-mode RamWizz tool, filtered per stick and sorted |
| `Diagnostics.*`        | Optional debug logging, only installed with `Debug=true`                       |
| `Hook.*`               | Thin wrapper over the PCBS2.XPL hook service                                   |
| `xpl_api.h`            | PCBS2.XPL's addon API: export signatures and `XPL_ResolveApi`                  |
| `version.h` / `.rc`    | Version number and DLL file properties                                         |

## 🔬 How It Works

PC Building Simulator 2 is a 64-bit Unity IL2CPP game whose RAM types are a fixed enum with a name table for DDR3, DDR4 and DDR5. RamLoader loads as a PCBS2.XPL addon and teaches the game a few more values for that enum, at every place the game turns a RAM type into text, a clock or a voltage.

1. **Load** - PCBS2.XPL calls `XPL_Initialize` on the main thread, before the game loads its parts. The addon reads `PCBS2.RamLoader.ini` and validates every RAM type.
2. **Register** - It resolves the game's RAM classes by name, reads the built-in type names and registers the custom types next to them, skipping any that would collide.
3. **Parse** - A hook on the game's enum parser recognises the custom names in part files, so RAM sticks and motherboards can reference them.
4. **Name** - Hooks on the RAM type name lookup and on `Enum.ToString` return the custom names, so filters and part details show them instead of a number.
5. **CPU memory** - For a custom type or DDR3, the CPU memory profile borrows the first stock type the CPU supports (DDR4 if it lists none), and the default memory speed is raised to the highest configured step.
6. **BIOS** - After the game sets the RAM clock, XMP is corrected to the best fitting custom step and the timings are recalculated. The voltage requirement scales from `VoltageStandard` to `VoltageMax`, and the BIOS voltage cap is raised if needed.
7. **RamWizz** - The frequency list of the career-mode tool gets the custom steps and is kept in ascending order. When a stick is selected, only the clocks of its RAM type are shown; DDR4 and DDR5 keep the game's own list.
8. **Stay out of the way** - If a required step fails, the addon reports it and PCBS2.XPL removes its hooks again. If an optional feature fails, only that feature is switched off.

```
XPL_Initialize
     │  read + validate PCBS2.RamLoader.ini
     ▼
Register
     │  resolve RAM classes by name, add custom types
     ▼
Parse hook
     │  custom names in part files -> custom IDs
     ▼
Name hooks
     │  custom IDs -> custom names in UI and filters
     ▼
CPU / BIOS / RamWizz hooks
     │  memory profile, XMP clock, timings, voltage, frequencies
     ▼
Ready (no per-frame work)
```

## 📖 Usage Notes

### Note 1: Defining a RAM type

Add a `[RamType.<Name>]` section with an `Id` between 100 and 999, the two voltages and the clock steps. Restart the game. The type now exists in game under its `DisplayName`. Set `Enabled=false` to turn it off again.

### Note 2: Making parts that use a custom RAM type

RamLoader registers the *RAM type* - it does not create RAM sticks, motherboards or CPUs. It works best with parts created in [PCBS2 Part Creator](https://www.nexusmods.com/pcbuildingsimulator2/mods/102), which writes the right fields for you; [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL) then loads them. If you write the part files by hand:

- **RAM and motherboard**: set the RAM type to the `DisplayName` you defined, e.g. `DDR1`.
- **CPU**: nothing to change. The game only lets a CPU support DDR4 and DDR5, so a custom type can't be listed there anyway. RamLoader borrows the CPU's DDR4 or DDR5 memory profile for the custom type instead and raises its default memory speed to the highest configured step.

Keep `Id` and `DisplayName` stable once parts use them. Changing them later can break existing parts and saved builds.

### Note 3: Clock steps and voltages

`FrequencySteps` drives both the BIOS and RamWizz. XMP picks the highest step that does not exceed the stick's max speed, and the CPU's default memory speed is raised to the highest step. The voltage requirement in the BIOS rises linearly from the stick's own voltage at its rated speed to its max voltage at the highest step; `VoltageStandard` and `VoltageMax` stand in when a stick does not define them. A type without steps still works, but the BIOS and RamWizz keep the game's built-in behaviour for it.

### Note 4: Removing the addon and save safety

Saved builds can reference custom parts and RAM types. If you remove RamLoader (or the custom parts) later, use [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL)'s SaveFix, so saves that referenced the now-missing content still load.

### Note 5: Debug mode

`Debug=true` adds the resolved field offsets, the built-in type names, one line per hook and a short trace of the RAM the BIOS works with. Leave it off unless you are diagnosing a problem.

## 🐛 Troubleshooting

Most issues can be read straight from `PCBS2.RamLoader.log` next to the DLL. Lines starting with `[!]` are warnings, lines starting with `[-]` are errors. Check the log first.

### The addon doesn't load

**Symptoms**: No `PCBS2.RamLoader.log` appears, or PCBS2.XPL's own log doesn't list the addon.

**Solutions**:

- Confirm the DLL is somewhere inside the `addons` folder.
- Confirm PCBS2.XPL itself is installed and working, and that its log lists `PCBS2.RamLoader` under loaded addons.
- If the log says `[-] PCBS2.XPL hook service not found`, update PCBS2.XPL.

### A RAM type doesn't show up

**Symptoms**: The addon loads but a type isn't in game.

**Solutions**:

- Look for a `[!] [RamType.<Name>] ...; skipped` line. It names the problem, for example an `Id` outside 100 to 999, a duplicate, or `VoltageMax` below `VoltageStandard`.
- `[!] <Name> skipped: name collides with a native RAM type` means the `DisplayName` matches `DDR4` or `DDR5`. Pick another name.
- `DDR3 is built in, use EnableDDR3 in [General] instead` means a section tried to define DDR3. Remove it and set `EnableDDR3=true`, see [DDR3](#ddr3).
- `[!] Unknown key ignored` usually points to a typo in a key name.
- Check that the part files use exactly the `DisplayName` from the ini.

### The shop filter shows a number instead of the name

**Symptoms**: Parts work, but the filter lists a raw number such as `100`.

**Solutions**:

- Look for `[!] Custom RAM types may show the raw id` in the log. It means a name hook could not be installed, usually after a game update. Open an [issue](https://github.com/PCBSPartCreator/PCBS2.RamLoader/issues) with the log.

### The BIOS ignores the custom clock steps

**Symptoms**: XMP or the voltage does not follow the configured values.

**Solutions**:

- Check that the type has `FrequencySteps`. Without them the BIOS keeps its built-in behaviour (the log says so on startup).
- Look for `[!] BIOS keeps native behaviour for custom RAM types` or a `Field not found` line, and report it with the log.
- If the voltage cap does not rise, confirm `RaiseVoltageLimit=true`.

### RamWizz lists every frequency for every stick

**Symptoms**: A DDR4 stick shows the DDR1 / DDR2 clocks, or a custom stick shows the clocks of other types.

**Solutions**:

- Look for `[!] RamWizz: module filter not available` in the log. The filter hooks two compiler-generated methods of RamWizz whose names can change with a game update. Open an [issue](https://github.com/PCBSPartCreator/PCBS2.RamLoader/issues) with the log.
- With `Debug=true`, `[!] RamWizz: no RAM type for module ...` means a selected stick could not be matched to its RAM type. Please include that line in the report.
- If the list is complete but unsorted, `Debug=true` shows why the sort was skipped (`frequency sort ...` or `dictionary ...` lines). The frequencies still work, only the order is off.

### "Config not readable" / "saved as UTF-16"

**Symptoms**: The log reports a config error and the addon stays disabled.

**Solutions**:

- Save `PCBS2.RamLoader.ini` as UTF-8. Some editors offer "Unicode" as an option, which is UTF-16.
- To start over, delete the file and launch the game once. The addon recreates it with the defaults.

### "Fault in ..." in the log

**Symptoms**: A line like `[-] Fault in BiosConfig.SetRAMClock; feature disabled for this session`.

**Solutions**:

- The addon caught an unexpected memory layout and switched that one feature off to keep the game running. This usually follows a game update. Open an [issue](https://github.com/PCBSPartCreator/PCBS2.RamLoader/issues) with the log (set `Debug=true` first for more detail).

## © Credits

- **[PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL)** - the mod loader that hosts this addon and provides the shared hook service

---

<div align="center">

**Made with ❤️ by anonymus637**  
<sub>Parts of this project and its documentation were created with the help of AI.</sub>
</div>
