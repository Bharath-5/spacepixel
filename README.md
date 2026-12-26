# SpacePixel

**Is your graphics driver working correctly?** SpacePixel finds out with one click. It runs hundreds of small tests on your
graphics card, compares every result with the right answer, and tells you in plain words what it found.

It is also a space shooter: you can play while it tests.

![Gameplay](docs/images/gameplay.gif)

## Get started (Windows)
1. **Download** the newest version from the [Releases page](https://github.com/Bharath-5/spacepixel/releases/latest).
   Most people need the file that ends in `windows-x64.zip`.
2. **Extract it:** right-click the file, then choose *Extract All*.
3. **Double-click `spacepixel.exe`.** Windows may say it does not know the publisher, because the program is not signed.
   Choose *More info*, then *Run anyway*.
4. **Press Start.** "Check my drivers" is already selected.

It takes a few minutes. A window with the game opens now and then; that is part of the test. Save your work first: a faulty
driver can freeze the screen.

![The window](docs/images/gui.png)

## What the result means
| Result | What it means | What to do |
|---|---|---|
| **No problems found** | Everything your driver supports gave the right results | Nothing |
| **Only known problems** | The only faults are ones we already know in this driver | Usually nothing. A newer driver may fix them |
| **New problems found** | A wrong result, a crash or a freeze that we did not know about | Update your graphics driver and check again. If it stays, [tell us](https://github.com/Bharath-5/spacepixel/issues) |

**Open report** shows the details, with pictures of what went wrong. It is a single file, `report.html`, that you can send to others.

**"Skipped" is not an error.** It means that your graphics card does not have that feature.

## What else it can do
| Choose | To |
|---|---|
| Play the game | Play while it tests. Arrow keys or WASD move, space fires, Esc quits |
| Watch it play itself | Sit back |
| Stress the GPU | Load the graphics card for as long as you like and check every result |
| Measure speed | See how fast it is |
| Compare two runs | See what a driver update made better or worse |
| Test every feature | Run the tests of one API in detail |

It tests **Vulkan, OpenCL, Direct3D 11 and Direct3D 12**, the ways in which games and programs talk to a graphics card.

## Questions
- **Nothing is found for OpenCL or Vulkan.** Your driver may not include it. Install the driver from the website of NVIDIA, AMD or Intel
  instead of the one from Windows Update.
- **Which file do I need?** `windows-x64` for nearly every PC, `windows-arm64` for Windows on Arm, `windows-x86` for 32-bit Windows.
- **Does it send anything over the internet?** No. The results stay in the folder `results` next to the program.
- **How do I remove it?** Delete the folder.

## Linux
Download the file that ends in `linux-x64.tar.gz` (for Ubuntu 24.04 or anything newer), then:
```
tar -xf SpacePixel-*-linux-x64.tar.gz
cd SpacePixel-*-linux-x64
./spacepixel
```
Direct3D exists only on Windows.

## More
- [All options and modes](docs/GUIDE.md), including the command line
- [Known driver issues](docs/KNOWN-ISSUES.md): the faults it has found so far
- [Building and developing](docs/DEVELOPER.md)

[MIT licence](LICENSE)
