# Death Stranding VR: first person and hands (work in progress)

A first person view and VR controller support for Death Stranding Director's Cut. It is built on [Death Stranding VR](https://github.com/scubasteve2365/DeathStrandingVR) by scubasteve2365, version 1.2, which makes the game run in VR in third person.

**[Download the latest version](https://github.com/TrueGamerzOnly/Death-Stranding-VR-First-Person-WIP/releases/latest)**

**This is a test version.** Expect bugs. So far it has been played on one PC.

## A new version is coming

The next version adds many more hand moves, modeled on petonexus' [Death Stranding 2 VR mod](https://github.com/petonexus/ds2-vr): climbing ladders and ropes hand over hand, reloading, punching and throwing by hand, a HUD on your wrist and more. It comes out here once it has been tested in the headset.

## What this version does

- First person on foot: you look out of Sam's eyes, with his head and hair hidden
- First person on bikes, and the view tilts with hills and bumps
- VR controllers work as the gamepad, and you aim with your right hand
- Sam's arms follow your hands
- Reach behind your lower back and grip for your last tool or weapon. Keep holding for the wheel
- Vibration in both controllers
- Route line, laser beams and the Bola gun's line drawn for both eyes

Less tested: first person in trucks, and grabbing packages with each hand (let go over your shoulder to put one on Sam's back).

## What you need

- The Steam version of Death Stranding Director's Cut, game version 1.0.0.4
- A PC VR headset with a 64-bit OpenXR runtime (SteamVR or Virtual Desktop's VDXR)
- VR controllers or a gamepad

**Offline only.** Like the original, the mod blocks the game's network connections.

## Install

1. Download the zip, right-click it and choose Extract All.
2. Close the game. Double-click `Install Death Stranding VR.bat` in the extracted folder and type 1. It finds the game and copies two files into its folder. If you already have Death Stranding VR 1.2, this replaces it.
3. Start SteamVR or connect Virtual Desktop, then start the game from Steam.
4. **Turn on first person:** hold both thumbsticks in for half a second to open the mod's menu, then set GENERAL > View to first person. The other settings are under 1ST PERSON.

To uninstall, run the same bat and type 2. To go back to the original mod, run the installer from its own download.

## VR controller buttons in first person

| Control | What it does |
|---|---|
| Left trigger, or left grip | L2 (left hand, aim) |
| Right trigger, or right grip | R2 (right hand, shoot) |
| Right stick left / right | Turn |
| Right stick up | R1 |
| Right stick down | L1. While you hold it down, the left stick is the D-pad |
| Grip behind your lower back | Last tool or weapon. Held: the wheel |
| A / B / X / Y | Cross / Circle / Square / Triangle |
| Menu button | Options. Held: touch pad |

## Something not working?

Open a report under [Issues](https://github.com/TrueGamerzOnly/Death-Stranding-VR-First-Person-WIP/issues) and attach `DeathStrandingVR.log` from the game folder, before you start the game again. Please report problems with this version here, not to the original mod's author.

## Credits

- **scubasteve2365**, author of [Death Stranding VR](https://github.com/scubasteve2365/DeathStrandingVR), which this is built on. To support that work, see the [original readme](README-original.md). It also has the performance tips and the steps for building from source.
- MinHook, the Khronos OpenXR loader and the others in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt)

MIT license, see [LICENSE](LICENSE). This is a fan mod, not made or approved by Kojima Productions or the game's publishers. It contains no game files.
