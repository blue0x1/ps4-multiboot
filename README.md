<p align="center">
  <img src="docs/banner.png" alt="PS4 Multiboot" width="100%">
</p>

<h1 align="center">PS4 Multiboot</h1>

<p align="center">
  <img src="https://img.shields.io/badge/platform-PS4-003791?logo=playstation&logoColor=white" alt="Platform: PS4">
  <img src="https://img.shields.io/badge/distro-any-2ea043?logo=linux&logoColor=white" alt="Distro: any">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--2.0-blue" alt="License: GPL-2.0"></a>
  <a href="https://github.com/blue0x1/ps4-multiboot/releases"><img src="https://img.shields.io/github/downloads/blue0x1/ps4-multiboot/total?label=downloads" alt="Downloads"></a>
</p>

One menu to install and boot Linux on a jailbroken PlayStation 4, all from the controller. Use any distro you like: copy its rootfs archive to the PS4 and it appears in the menu, ready to install. The installer adds everything the PS4 needs by itself. No PC tools, partitioning or USB stick are needed.

Created by **[Chokri Hammedi (blue0x1)](https://github.com/blue0x1)**. Based on [Kali Linux for PS4](https://github.com/blue0x1/kali-ps4).

## Features

- **Boot menu on the TV**: one card per distro with its own name and logo. Installed ones start with X, new ones install. The first installed distro starts by itself after 10 seconds.
- **Any distro you choose**: drop in any x86_64 Linux rootfs archive (`.tar.xz`, `.tar.gz` or `.tar.bz2`). The installer adds the PS4 kernel modules and firmware, the HDMI fix, the display settings and a login.
- **3D graphics**: OpenGL 4.5 and Vulkan 1.3 on the PS4 GPU, with the desktop accelerated, from an optional Mesa build for the PS4 (see [3D graphics](#3d-graphics)).
- **Several distros side by side**, each in its own file on the PS4's internal drive (`/user/home/<name>-ps4.img`). The PS4 system software and its other data are not touched, and nothing is repartitioned.
- **Install to the PS4 or to a USB drive**, chosen per distro.
- **Controller support**: a DualShock 4 on a USB cable (left/right to choose, X to confirm, Circle to go back) or a USB keyboard.

## Screenshots

![The boot menu: two installed distros and one ready to install](docs/screenshots/menu.png)

## Requirements

- A jailbroken PS4 with **GoldHEN** (for its FTP server and payload loader), on firmware 5.05 to 14.02. The Linux loader inside the payload finds the firmware and the southbridge by itself. Tested on 12.50, 14.00 and 14.02.
- A PC on the same network with an FTP client (for example FileZilla).
- Free space on the PS4 for each distro installed on it: its disk (you choose the size when installing, from about 6 GB for EmuFive; 16 GB is suggested) plus 10 GB always left free for the PS4. Or a USB drive of 8 GB or more per distro.
- Optional: a DualShock 4 with a USB cable, or a USB keyboard.

Consoles: tested on the PS4 Pro (Belize southbridge). Later Slims and Pros with the Baikal southbridge (many CUH-21xx/22xx and CUH-71xx/72xx) are experimental: Linux starts and the display works, but USB drives may not be writable yet. The original PS4 (CUH-10xx/11xx, Aeolia) works since beta 8 (tested on a CUH-1004A on 14.02, and on a fat PS4 with the internal drive).

## Install

1. Download from the Releases page: `bzImage`, `initramfs.cpio.gz`, `bootargs.txt` and a payload: `linux-2048mb.bin` (normal) or `linux-2048mb-gaming.bin` (all 4 GPU engines on a PS4 Pro, see [Gaming payload](#gaming-payload-all-4-gpu-engines-on-the-ps4-pro)); on firmware 14.02 `linux-2048mb-14.02.bin` or `linux-2048mb-14.02-gaming.bin` instead, and `ps4-mesa.tar.xz` for 3D graphics (optional, recommended).

2. Get the rootfs archive of each distro you want and name it `<name>-ps4-rootfs.tar.xz` (or `.tar.gz`, `.tar.bz2`, keeping its own extension), for example `debian-ps4-rootfs.tar.xz` (see [Choosing a distro](#choosing-a-distro)).

3. Turn on GoldHEN's FTP server and copy the files to the PS4 (port 2121):

   | File | Folder on the PS4 |
   |---|---|
   | `bzImage`, `initramfs.cpio.gz`, `bootargs.txt` | `/data/linux/boot/` |
   | `<name>-ps4-rootfs.tar.xz` / `.tar.gz` / `.tar.bz2` (one per distro) | `/user/home/` |
   | `ps4-mesa.tar.xz` (optional, 3D graphics) | `/user/home/` |
   | `linux-2048mb.bin` and/or `linux-2048mb-gaming.bin` (14.02: `linux-2048mb-14.02.bin`, `linux-2048mb-14.02-gaming.bin`) | `/data/payloads/` |

   In FileZilla, set **Transfer → Transfer type → Binary** first. In ASCII or Auto mode some bytes of `bzImage` and the other files get changed, and Linux does not start ([#18](https://github.com/blue0x1/ps4-multiboot/issues/18)).

4. Run `linux-2048mb.bin` or `linux-2048mb-gaming.bin` (on 14.02: `linux-2048mb-14.02.bin` or `linux-2048mb-14.02-gaming.bin`) from GoldHEN's payload menu. On 14.02 the first run can turn the PS4 off; run it again.

   > **Be patient:** after the payload starts, the TV can show **"No signal" or a black screen for 1 to 2 minutes** while Linux starts. This is normal.

5. In the menu, pick a distro, then **Install to PS4** or **Install to USB drive**. For the PS4, choose how big its disk will be (Left / Right 2 GB, L1 / R1 16 GB): a bigger disk has more room but takes longer to create, and it cannot be resized later. A full desktop distro takes about 10 to 15 minutes, a minimal one a few minutes. If something fails, the screen offers **Back to the menu** or **Text mode** (a console with the details, for a keyboard).

## Choosing a distro

You are free to use any distro. The only requirement: its root filesystem for x86_64 (amd64), packed as `.tar.xz`, `.tar.gz` or `.tar.bz2`. ISO files do not work.

Archives come in two kinds:

| Kind | Where to find it | What you get |
|---|---|---|
| **With a desktop** | Distros made for PS4 Linux, for example on [ps4linux.com/downloads](https://ps4linux.com/downloads/) | Boots straight to a desktop |
| **Minimal** | Official rootfs archives, for example on [images.linuxcontainers.org](https://images.linuxcontainers.org/images/) (open `<distro>/<version>/amd64/default/<date>/` and download `rootfs.tar.xz`) | A text login; add a desktop yourself (below) |

PS4 Linux distros built for an older kernel may include their own 3D graphics drivers; their desktop works, but those 3D features may not.

### Adding a desktop to a minimal distro

Plug in a network cable (or join [Wi-Fi](#wi-fi)), log in, and install a desktop. Then restart, and the PS4 boots to a graphical login.

Debian or Ubuntu:

```bash
sudo apt update && sudo apt install xfce4 lightdm
```

Fedora:

```bash
sudo dnf install @xfce-desktop-environment && sudo systemctl set-default graphical.target
```

Arch:

```bash
sudo pacman -Syu xfce4 lightdm lightdm-gtk-greeter && sudo systemctl enable lightdm
```

If `sudo` is missing, run the same command after `su -` (the root password is the same as the user's, see [Logins](#logins)). Light desktops (XFCE, LXQt, MATE) work best, especially without [3D graphics](#3d-graphics).

## What the installer adds

After unpacking an archive, the installer adds what the PS4 needs (all of it is inside `initramfs.cpio.gz`):

- the PS4 kernel modules and extra firmware,
- a service that keeps the PS4 Slim/Pro HDMI output on,
- X display settings for the PS4 GPU,
- 3D graphics, when `ps4-mesa.tar.xz` is in `/user/home/` (see below),
- the hostname `<name>-ps4` and the root filesystem entry in `/etc/fstab`,
- a login when the archive has none: user `<name>`, password `<name>` (root gets the same password).

The distro's name and logo are found automatically: from the archive itself (read in the background while the menu is up), then from the installed system. A distro without a logo file shows the first letter of its name.

## 3D graphics

The standard Mesa graphics driver in distros does not recognize the PS4 GPU, so on its own a distro draws everything in software. `ps4-mesa.tar.xz` from the Releases page is Mesa built with patches for the PS4 GPU (Liverpool on the PS4 and Slim, Gladius on the Pro). With it you get OpenGL 4.5, Vulkan 1.3 and a GPU-accelerated desktop. It installs into `/opt/ps4-mesa` and leaves the distro's own Mesa untouched.

- **New installs:** copy `ps4-mesa.tar.xz` to `/user/home/` once. Every distro installed after that gets it automatically.
- **A distro that is already installed:** copy `ps4-mesa.tar.xz` into it (with `scp`, `wget` or a USB stick), then run this and restart:

  ```bash
  sudo tar -xJf ps4-mesa.tar.xz -C / && sudo /opt/ps4-mesa/bin/ps4-mesa-enable
  ```

- **Check it:** `/opt/ps4-mesa/bin/ps4-mesa-check` (needs `mesa-utils` and `vulkan-tools`) shows the PS4 GPU for OpenGL and Vulkan.
- **Turn it off:** `sudo /opt/ps4-mesa/bin/ps4-mesa-enable --undo`, then restart.

It needs glibc 2.38 or newer, which current distros have (Debian 13, Ubuntu 24.04, Kali, Parrot 7, Fedora 39, Arch and newer). The installer skips it on older distros, which keep software rendering. Tested on a PS4 Pro; the PS4 and PS4 Slim GPU use the same patches.

### Gaming payload: all 4 GPU engines on the PS4 Pro

The PS4 system leaves half of the PS4 Pro's GPU (2 of its 4 shader engines) switched off unless a Pro-enhanced game runs, and Linux started from there keeps it that way. `linux-2048mb.bin` (normal) starts Linux like that. `linux-2048mb-gaming.bin` first asks the PS4 system to switch all 4 on, the same way it does for those games, then starts Linux. That is about twice the GPU compute. On firmware 14.00 it waits until the GPU has switched (up to 20 seconds, with a notification); on other firmware it waits 5 seconds. If the switch fails, Linux starts with 2 engines as before. Other PS4 models start Linux straight away. Use the gaming payload for games and emulators; use the normal one if a system shows a black screen or freezes with it.

## Logins

If the archive has its own user, log in with it. If it has none, the installer creates one: user `<name>`, password `<name>` (for `debian-ps4-rootfs.tar.xz`: `debian` / `debian`), and gives root the same password. Change both right away with `passwd` and `sudo passwd root`.

## Wi-Fi

A network cable works without any setup. To join Wi-Fi, open a terminal and run these two commands, with your own network name and password (distros with NetworkManager, which most desktop distros have):

```bash
sudo nmcli con add type wifi con-name home-wifi ifname wlan0 ssid "YOUR_WIFI_NAME" wifi-sec.key-mgmt wpa-psk wifi-sec.psk "YOUR_WIFI_PASSWORD"
sudo nmcli con up home-wifi
```

The PS4 joins it again at every boot. If it does not connect:

- Turn off MAC address randomization, which the PS4 Wi-Fi chip often fails with, then run `sudo nmcli con up home-wifi` again:

  ```bash
  printf '[device]\nwifi.scan-rand-mac-address=no\n\n[connection]\nwifi.cloned-mac-address=preserve\n' | sudo tee /etc/NetworkManager/conf.d/90-ps4-wifi.conf
  sudo systemctl restart NetworkManager
  ```

- Use your router's 2.4 GHz network if it has a separate one, and WPA2 rather than WPA3 only.

## Everyday use

Run the payload. With one distro installed it starts straight away; with more, the menu appears. Shut down or restart from Linux to go back to the PS4 system.

## Add, reinstall or remove a distro

- **Add:** copy its `<name>-ps4-rootfs.tar.xz` (or `.tar.gz`, `.tar.bz2`) to `/user/home/`. It appears in the menu with **Install**.
- **Reinstall:** delete `/user/home/<name>-ps4.img` over FTP.
- **Remove:** delete `/user/home/<name>-ps4.img` and its `<name>-ps4-rootfs` archive.
- **USB install:** reformat the drive on a PC.

## Troubleshooting

<details>
<summary><b>Black screen or "No signal" when the desktop starts</b></summary>

The boot screen shows, then the screen goes black when the login screen or desktop starts ([#13](https://github.com/blue0x1/ps4-multiboot/issues/13), [#30](https://github.com/blue0x1/ps4-multiboot/issues/30)). The desktop picked a mode the PS4's HDMI chip can't send, for example 1080p at 120 Hz on a high refresh rate monitor, or a mode with a very high pixel clock. Make X use plain 1080p 60 Hz (fix from [@cabezon8705](https://github.com/cabezon8705) in [#30](https://github.com/blue0x1/ps4-multiboot/issues/30#issuecomment-7400136508)):

1. When the screen is black, press **Ctrl+Alt+F3** on a USB keyboard and log in.
2. Find the VT that X runs on (`vt1` or `vt2` in the output):
   ```bash
   ps aux | grep Xorg
   ```
3. Test the mode. `xrandr` only works from X's own VT, so switch to it first (here VT 2; X's output is usually `HDMI-1`, check with `xrandr`):
   ```bash
   sudo -s
   export DISPLAY=:0 XAUTHORITY=$(ls /run/sddm/xauth_* | head -1)
   chvt 2 && sleep 1 && xrandr --newmode "1080p60" 148.50 1920 2008 2052 2200 1080 1084 1089 1125 +hsync +vsync && xrandr --addmode HDMI-1 "1080p60" && xrandr --output HDMI-1 --mode "1080p60"
   ```
4. If the picture comes back, make it permanent in `/etc/X11/xorg.conf.d/10-ps4-hdmi.conf` (for example with `sudo nano`):
   ```
   Section "Device"
       Identifier "PS4GPU"
       Driver "modesetting"
       Option "Monitor-HDMI-1" "PS4Monitor"
   EndSection

   Section "Monitor"
       Identifier "PS4Monitor"
       Modeline "1080p60" 148.50 1920 2008 2052 2200 1080 1084 1089 1125 +hsync +vsync
       Option "PreferredMode" "1080p60"
   EndSection

   Section "Screen"
       Identifier "DefaultScreen"
       Device "PS4GPU"
       Monitor "PS4Monitor"
       DefaultDepth 24
       SubSection "Display"
           Depth 24
           Modes "1080p60"
       EndSubSection
   EndSection
   ```
5. Reboot. If a typo in the file stops the login screen from starting, fix it from Ctrl+Alt+F3 and run `sudo systemctl restart sddm` (or your distro's display manager).

</details>

## Build from source

You need a Linux PC with Docker, git, make and about 30 GB of free disk space.

```bash
make kernel initramfs        # PS4 kernel and the boot menu with the installer
make mesa                    # 3D graphics: out/ps4-mesa.tar.xz
make payload LOADER=<file> [LOADER_1402=<file>]   # out/linux-2048mb.bin and -gaming.bin from the original Linux loader; with WebKitty's 14.02 loader also the 14.02 pair
make ps4-files               # copies the files for the PS4 into ps4-files/
```

Optional: `make rootfs DISTRO=<name>` builds a rootfs archive with a desktop already installed, from a folder in `config/` (Docker base image, default login and package lists). Archives built this way carry their menu name and logo at the start (`etc/ps4-distro/`), so the menu shows them instantly. A rootfs can also carry its own start image as `etc/ps4-distro/splash.bgra.gz` (gzip of a little-endian u32 width and height, then 1920x1080 BGRX pixels): the menu shows it full screen when it hands over to that system, so no Linux text appears before the system's own screen.

Kernel command-line options (in `bootargs.txt`):

| Option | Effect |
|---|---|
| `ps4_default=<name>` | Card selected when the menu opens |
| `ps4_root=LABEL=…` / `UUID=…` / `/dev/…` | Boot this root directly, no menu |
| `ps4_rootwait=30` | Wait longer for a slow USB drive |
| `ps4_rescue` | Open a shell before anything else |
| `ps4_disk_size=24G` | Size of a new disk on the PS4 without asking (`24`, `24G` or `24576M`), kept between the distro's minimum and the free space |
| `quiet loglevel=1` | No kernel or system text on the screen while starting (in the default `bootargs.txt`; remove both to see the boot messages) |
| `amdgpu.gttsize=5120 ttm.pages_limit=1310720` | Lets the GPU use up to 5 GB of system RAM besides its own 2 GB (in the default `bootargs.txt`). Large games such as Teardown in EmuFive need it; without it they stop with GPU out of memory. Nothing is reserved up front |
| `crashkernel=32M@512M` | Keeps 32 MB of RAM aside for Windows for PS4, which starts through the kernel's crash path (in the default `bootargs.txt`). Other systems only lose those 32 MB |

## Project layout

| Path | Contents |
|---|---|
| `initramfs/init` | Boot logic: finds distros, runs the menu, installs and sets up any rootfs for the PS4 |
| `initramfs/fbui.c` | Menu and install screens, controller input, logo conversion, archive scanning |
| `initramfs/blockmap.c` | Maps the image files on the PS4 drive without writing the PS4's file system |
| `initramfs/ps4hdmi.c` | Keeps the PS4 Slim/Pro HDMI output on |
| `initramfs/stb_image.h` | PNG and JPEG decoder for logos ([stb](https://github.com/nothings/stb), public domain / MIT) |
| `payload/` | `linux-2048mb.bin` (normal) and `linux-2048mb-gaming.bin` (switches the PS4 Pro GPU to 4 engines first): each runs the original Linux loader packed behind it |
| `patches/mesa/`, `overlay-mesa/` | Mesa patches for the PS4 GPU, and the `ps4-mesa-*` helpers in the 3D graphics bundle |
| `config/`, `docker/`, `scripts/`, `overlay/` | Build system, and settings for the optional `make rootfs` archives |
| `assets/logos/`, `tools/` | Built-in logos, font and logo converters, HDMI bridge debugging tool |

## Credits


- [Strawberry](https://gitlab.com/rmuxnet/linux) by rmuxnet (branch `ps4/7.3.3`): the PS4 Linux kernel. Its release files are built from it with its own `build.sh` (`use=General lto=ThinLTO`), plus the extra drivers in `config/ps4.config`.
- [Mesa](https://mesa3d.org/): the optional 3D graphics bundle, with the patches in `patches/mesa/`.
- [GoldHEN](https://github.com/GoldHEN/GoldHEN): the jailbreak, FTP server and payload loader this project relies on.
- [ps4-payload-sdk](https://github.com/Scene-Collective/ps4-payload-sdk) by Scene Collective: the payload SDK `payload/` is built with. The Linux loader inside `linux-2048mb.bin` is the community PS4 Linux payload, unchanged.
- [WebKitty](https://github.com/ArabPixel/WebKitty) by ArabPixel: the firmware 14.02 Linux loader inside `linux-2048mb-14.02.bin`, unchanged.
- [BusyBox](https://busybox.net/), [cryptsetup](https://gitlab.com/cryptsetup/cryptsetup), [e2fsprogs](https://e2fsprogs.sourceforge.net/), [util-linux](https://github.com/util-linux/util-linux) and [XZ Utils](https://tukaani.org/xz/): tools inside the boot image.
- [stb](https://github.com/nothings/stb): the PNG and JPEG decoder for logos.

## Support the project

If PS4 Multiboot is useful to you, you can support the project with Bitcoin:

BTC: `bc1qurykr6wjwsajpatrsyhmvutz3xy526jumncm4l`

## License

Copyright (C) 2026 [Chokri Hammedi (blue0x1)](https://github.com/blue0x1).

The project code is GPL-2.0 (see `LICENSE`). `initramfs/stb_image.h` is public domain / MIT. The release files also contain the Linux kernel (GPLv2), BusyBox (GPLv2), XZ Utils and distro packages under their own licenses. Distro names and logos are trademarks of their owners; this project is not affiliated with them.
