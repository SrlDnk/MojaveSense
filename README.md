**English** · [Русский](README.ru.md)

# MojaveSense

![The Strip at night](docs/vegas.gif)

This mod adds DualSense support to Fallout: New Vegas: adaptive triggers, separate haptics in each grip, and PlayStation buttons instead of Xbox ones.

The haptics come from the game's own sounds. On first launch the mod goes through the sound files, including the ones from your mods, and turns them into vibration. That's why a shotgun doesn't feel like a laser, and a vault door doesn't feel like a grenade.

## Requirements

- Fallout: New Vegas 1.4.0.525
- [xNVSE](https://github.com/xNVSE/NVSE/releases) 6.4 or newer
- A DualSense and a USB cable

Everything works over the cable. Over Bluetooth you keep the adaptive triggers, but the haptics drop to plain rumble, like on an Xbox pad.

## Installation

Downloads are on the [releases page](https://github.com/SrlDnk/MojaveSense/releases/latest).

**Mod Organizer 2.** Install `MojaveSense-1.1.0-FOMOD.zip`. It asks for a menu language and which HUD you use.

MO2 can't put files next to the game executable on its own. Copy `xinput1_3.dll` and `MojaveSense.ini` from the `Root` folder of the archive to where `FalloutNV.exe` is. If you have [Root Builder](https://github.com/Kezyma/ModOrganizer-Plugins/blob/main/docs/rootbuilder.md), pick it in the installer and it does this for you.

**Manual.** Unpack `MojaveSense-1.1.0-EN.zip` into the folder with `FalloutNV.exe` and let it merge `Data`.

If you use Vanilla UI Plus or Clean Vanilla HUD, unpack the matching `Patch` on top, or the button icons will be off. The FOMOD already has both patches.

If there is already an `xinput1_3.dll` from another mod next to the game, back it up. Only one can be active.

## Haptics

- **Shooting.** Depends on the weapon class, weight, damage and firing sound.
- **Reloading.** The magazine, bolt and lever follow the animation. Guns loaded one round at a time give you every round.
- **Jammed guns.** You feel your character smack or shake the gun. If an animation mod makes them blow through it, the haptics stream from the right hand to the left.
- **Melee.** A knife, a sledgehammer and a block all feel different, and hitting metal isn't like hitting flesh.
- **Explosions, machinery, big doors.** The farther away, the weaker. A blast on your left hits your left hand.
- **Swimming.** Water pushes on both palms with every stroke.
- **Damage.** You can tell which side you were hit from. A blast, a broken limb, a stagger and a knockdown don't feel like a bullet. Below a quarter of your health there's a heartbeat in the grips.
- **Locks and terminals.** Turning the pick, tension, a broken pick, terminal lines, right and wrong passwords.
- **V.A.T.S.** and **stimpaks.**
- **Long falls**, and **radiation**, which clicks like a Geiger counter.
- **Story moments.** Vault doors, the B-29 flyover, vertibirds, the REPCONN rockets, the Dead Money collar.

Other people's gunfire, footsteps, music, radio and dialogue don't vibrate.

## Adaptive triggers

Every gun has its own trigger. Resistance and kick depend on damage, weight, rate of fire and magazine size.

- **Pistols and revolvers.** A .22 clicks lightly, a Magnum kicks your finger.
- **Automatic rifles, SMGs, machine guns.** The trigger pushes back in time with the burst.
- **Lever guns and pump shotguns.** You can feel the action cycle after the shot.
- **The Gauss rifle** hums while you squeeze.
- **Empty magazine.** The trigger goes limp and the grips give a quiet click.

## Settings

Everything can be changed in game with [MCM Extender](https://www.nexusmods.com/newvegas/mods/93642). Without it, edit `Data\Config\MojaveSense.ini`.

| Setting | Values | |
| --- | --- | --- |
| `HapticLevel` | 0–100 | Overall strength |
| `ShotRumble` | 0–100 | Your own shots |
| `DamageRumble` | 0–100 | Damage taken |
| `WorldHaptics` | 0–100 | Explosions, machinery, scenes |
| `SoundEffects` | 0–100 | Reloads and other sound effects |
| `SwimHaptics` | 0–100 | Swimming |
| `Landing` | 0–100 | Falls |
| `Heartbeat` | 0–100 | Heartbeat |
| `Geiger` | 0–100 | Geiger counter |
| `Contact` | 0–100 | Your melee hits and sneak attacks |
| `Reactions` | 0–100 | Blocks, broken limbs, staggers, knockdowns, blasts |
| `Interface` | 0–100 | Locks, terminals, V.A.T.S., stimpaks |
| `L2`, `R2` | 0–8 | Adaptive trigger resistance |
| `AutoR2Extra` | 0–4 | Extra R2 resistance for automatics |
| `TriggerKick` | 0–8 | How hard R2 kicks back on a shot |
| `MeleeTrigger` | 0–8 | R2 resistance with melee weapons |

Zero turns an effect off.

## Troubleshooting

**The adaptive triggers work but the haptics are weak and all the same.** You're probably on Bluetooth, or the cable only charges. Also check that the DualSense isn't disabled in the Windows sound devices, since the haptics go through it. Its volume doesn't matter.

**Buttons press twice.** Turn off Steam Input for the game, or whatever other controller software is running.

**Xbox buttons are back.** An interface mod is overriding them. Place MojaveSense below it in the left pane of MO2 and check that you picked the right patch.

**The wrong thing vibrates, or the right one doesn't.** Set `Log=1` in the `MojaveSense.ini` next to the game, repeat the moment and attach `MojaveSense.log` to an [issue](https://github.com/SrlDnk/MojaveSense/issues). It shows which sound was playing and what the mod did with it.

**Uninstalling.** Disable the mod in MO2 and delete `xinput1_3.dll` and `MojaveSense.ini` from the game folder. After a manual install, also delete the files that came in `Data`.

## About the files

There are no game sounds in the download. The haptic bank is built on your computer and lives in `%LOCALAPPDATA%\MojaveSense`. You can delete it, and the next launch will build it again.

To build the mod yourself, see [docs/BUILD.md](docs/BUILD.md).

This is a fan mod. It isn't affiliated with Bethesda, Obsidian or Sony.

![NCR Kimball Victory!](docs/kimball.png)
