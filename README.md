# Voyager Source
Voyager Source aims to combine the best elements of every source engine branch, and all game code, into a single unified build, and to fix many issues with the engine. This project aims to be like Strata Source but open source so anybody can modify the code.


## Planned games
Currently, voyager source plans support for multiple games, including
- Portal 2
- Half Life 2 and its episodes 1, 2 and 3 (EP3 as complete as it was before it was cancelled)
- Team Fortress 2
- Early Dota 2
- Alien Swarm
- CSGO
Currently, only Portal 2 has been fully ported and compiles successfully, but more games will be worked on in the near future.
If the Left 4 Dead 1/2 source code comes out, that will be integrated as well.

## Features
* **Several bug fixes**
* **Visual Studio 2015 to 2026 build support**
* **VPhysics compiling from source** instead of from a binary blob (a precompiled library)
Currently only Portal 2 has been fully ported to the engine and compiles out of these games.


A complete list of planned features is available below

## Planned features
This list is subject to change as the branch is developed.
* Fix VPK loading in filesystem
* CMake
* Vulkan
* DX11 support?
* VPhysics Box3D
* Model loading for older games might need fixing (like Half Life 2)
* Cubemap fixes (HDR 3, etc)
* Port HL2 anniverary edition fixes
* Building and not requiring steam
* Port fixes from mapbase and nillerusrs source-engine
* Panorama working
* Fix many bugs in the CSGO engine branch caused by CSGO-specific hacks and logic
* Better C++ code plugin system (so programmers can make entities or add them from other games and distribute them in plugins)
* QT Hammer (maybe?)

## Contributing
Anyone is welcome to contribute. Simply make a pull request adding a feature, adding new source engine code or fixing a bug. Source mod code will not be added to the main repo as it should only contain games made by Valve Software (like HL2) or games like CSS made by Valve and another developer like Turtle Rock Studios.

## Bug reporting
If you encounter any bugs, report them on github!
Make sure to report a bug if nobody else has.

## Building
1. git clone the repo
2. Create the solution with CreateSolution_portal2.bat

## TODO
* Get EP3 building and working
* Fix puzzlemaker by using P2ACE decomp
* Fix steam controller support
* Fix CSGO build - currently a lot of code has been commented out or ifdefed, but some may not be properly ifdefed.

## Credits
* Developers at Valve - For making the source engine
* Nillerusr - for making source-engine
* Kisak Strike by SwagSoftware - vphysics fixes and cmake code
### Contributors
And all contributors working on the project including:
* Pepemimi / Zv
* theaperturecat