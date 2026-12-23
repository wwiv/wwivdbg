# WWIVbasic Debugger

The WWIVbasic debuger (wwivdbg.exe) is the Text modem (TUI) debugger
for debugging WWIVbasic scripts.

## Getting started

1. You must build a latest 5.9 WWIV BBSh here:
   https://github.com/wwivbbs/wwiv
   See https://github.com/wwivbbs/wwiv/blob/main/README.md for
   more information on building WWIV.

2. You must build wwivdbg.  It builds with CMake (3.21 or later), Ninja
   and vcpkg (a git submodule, used for all the dependencies).
   `CMakePresets.json` defines one preset per platform and build type:

   | Preset | Platform |
   | ------ | -------- |
   | `windows-x86-debug`, `windows-x86-release` | Windows, 32-bit MSVC |
   | `windows-arm64-debug`, `windows-arm64-release` | Windows, ARM64 MSVC |
   | `linux-debug`, `linux-release` | Linux or macOS, GCC/Clang |

   Run `cmake --list-presets` to see the ones available on your machine.
   Each preset builds into `_build/<preset-name>`.  The first configure
   builds all of the dependencies, so expect it to take a while.

   On Linux or macOS:

```shell
git submodule update --init
cmake --preset linux-debug
cmake --build --preset linux-debug
```

   On Windows, run the same commands (using `windows-x86-debug` or
   `windows-arm64-debug`) from a matching Visual Studio Native Tools
   prompt, or open the folder in Visual Studio, which reads
   `CMakePresets.json`.

3. To execute a script in debug mode, use the following command:

``` bbs -d --run_basic=SCRIPT.BAS ```

where ```script.bas``` is the name of a file located in the scripts/ 
directory configured in WWIVconfig.  This is typically just a directory
under the WWIV home dir named ```scripts```.

The ```-d``` command line parameter will cause *every* script invocation
to wait for the debuger to attach before executing, so only use it when
you are running and debuging things locally as sysop.

4. Using the debugger

   Attach from the Debug menu. The source window follows the script into
   the files it IMPORTs, and its title shows whether the script is paused,
   running or finished.

   | Key | Does |
   | --- | ---- |
   | F7 | Trace into: run one statement, stepping into functions |
   | F8 | Step over: run to the next statement at the same depth |
   | F9 | Run to the next breakpoint |
   | Ctrl-F2 | Stop the script |
   | Ctrl-B | Add a breakpoint on the cursor's line (or right-click) |

   Modules are named by their file, relative to the scripts directory
   (`hello.bas`, `lib/util.bas`), not by upper-case module names. See
   [DEBUGGER.md](https://github.com/wwivbbs/wwiv/blob/main/wwivbasic/docs/DEBUGGER.md)
   for the BBS side and its HTTP API.

5. Screenshots

![About](./docs/images/about.png)


![Attaching Debugger](./docs/images/attach.png)


![Attaching Debugger](./docs/images/attach.png)


![Adding Breakpoint](./docs/images/addbp.png)


![Breakpoint Properties](./docs/images/bp-props.png)


![Callstack while stepping](./docs/images/callstack.png)


![Variables while stepping](./docs/images/stepping.png)

