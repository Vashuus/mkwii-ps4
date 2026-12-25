<img width="4190" height="1232" alt="wiicomplogofinalfinalfinalev2MADEBY_INKWRECK_plzcredit" src="https://github.com/user-attachments/assets/df7a3f2e-5336-479a-b4c0-968dd578726d" />

![PROGRESS](https://img.shields.io/badge/working-no-red?style=for-the-badge)

# Mario Kart Wii for PS4

> 🚧 **Upcoming Port — Currently in Research & Development**
> This repository is an active effort to bring a native PlayStation 4 port of **Mario Kart Wii PAL (RMCP01)**, based on [WiiCompiled](https://github.com/patchzyy/wiicompiled) and forked from [Phi1ow/mkwii-ps5](https://github.com/Phi1ow/mkwii-ps5).
>
> **Status:** No public PS4 PKG/binary release is available yet. I am currently researching and testing the toolchain, graphics backend, and runtime requirements needed to compile this WiiCompiled build for jailbroken PS4 consoles.

A native PlayStation 4 port of **Mario Kart Wii PAL (RMCP01)**, made with static recompilation.

- Launches as a native application from the PS4 home screen *(planned)*.
- Statically recompiles the Wii game (no emulator, no interpreter, no JIT at runtime).
- Uses DualShock 4 controls mapped to a GameCube controller.

> Bring your own Mario Kart Wii PAL disc data. Other regions will not be supported.
>
> Targeting **PS4, PS4 Slim, and PS4 Pro** (jailbroken consoles).
>
> This version is being tested on a PS4 Slim/14.04 + GoldHEN.

### Planned Features & Current Status

| Feature | Status |
| --- | --- |
| Native GPU rendering | In research (adapting rendering backend for PS4) |
| Frame rate | Targeting 60 FPS (matching original game timing) |
| Controller | DualShock 4, GameCube button mapping |
| Saves | Local NAND in `UserData/NAND` |
| Game region | PAL, RMCP01 |
| Online play | Unavailable |

The game is designed around a 60 FPS cap because its physics and logic depend on that timing.

### Planned Requirements

Once the initial PS4 build is ready, you will need:

- A jailbroken **PS4 / PS4 Slim / PS4 Pro** capable of running homebrew packages (`.pkg`) or ELF payloads.
- Your own legal dump of **Mario Kart Wii PAL (RMCP01)**, with `DATA/sys/main.dol` and `DATA/files/rel/StaticR.rel`.
- Approximately 3 GB of available console storage.

> **Important:** No Nintendo code, disc images, extracted game files, or proprietary Sony libraries are included in this repository or any future releases.

### Controls (DualShock 4)

The port uses Mario Kart Wii's GameCube controller mode, so no Wii Remote motion gestures are required.

| DualShock 4 button | Action in Mario Kart Wii |
| --- | --- |
| Left stick | Steer; navigate menus |
| Cross (✕) | Accelerate; confirm menu selections |
| Circle (○) or R2 | Brake / reverse; hop and drift in manual mode. Circle also goes back in menus |
| Triangle (△) or L2 | Use an item; hold to trail items that support it |
| Square (□) or R1 | Look behind |
| D-pad, as you leave a jump | Perform a trick |
| D-pad up, while riding a bike | Start a wheelie |
| D-pad down, while riding a bike | End a wheelie |
| Options | Open the pause menu |

For manual drifting, hold Cross to accelerate, press R2 or Circle, and steer with the left stick. Release the drift button once sparks have charged to trigger a mini-turbo. Automatic drift does not provide manual mini-turbos.

Mappings follow Mario Kart Wii's GameCube control layout from the [Nintendo Mario Kart Wii manual](https://www.mariomayhem.com/downloads/mario_instruction_booklets/Mario_Kart_Wii-WII.pdf).

### Credits

- [WiiCompiled](https://github.com/patchzyy/wiicompiled): static recompilation and game runtime.
- [Phi1ow/mkwii-ps5](https://github.com/Phi1ow/mkwii-ps5): upstream console port reference and adaptation groundwork.
- Dolphin contributors: disc extraction tooling and the referenced Wii bootstrap layout.
- OpenOrbis / PS4 homebrew toolchain contributors: PS4 SDK and development environment.

### Repository status

The upstream source code and pinned dependency modifications are included as
the starting point for the PlayStation 4 port. The PS5 implementation remains
a reference; a separate PS4 bring-up scaffold in [ps4/](ps4/) uses a pinned
OpenOrbis/ps4-kit toolchain in Docker, not a host-installed toolchain. The
diagnostic app builds and has been launched on the reported PS4 test console,
confirming framebuffer output and controller input. AudioOut still fails to
open, and no PS4 game build or playable port has been verified.

> Curious about the story behind this project? Read [Vashuus Notes](vashuus.md).

