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

One menu to install and boot Linux on a jailbroken PlayStation 4, all from the controller. Copy any x86_64 distro's rootfs archive to the PS4 and it appears in the menu, ready to install. No PC tools, partitioning or USB stick needed — and the PS4 system software is never touched.

Created by **[Chokri Hammedi (blue0x1)](https://github.com/blue0x1)**. Based on [Kali Linux for PS4](https://github.com/blue0x1/kali-ps4).

![The boot menu: two installed distros and one ready to install](docs/screenshots/menu.png)

## Requirements

- A jailbroken PS4 with **GoldHEN** (FTP server + payload loader), firmware 5.05–14.02. The payload finds the firmware and southbridge by itself.
- A PC on the same network with an FTP client (e.g. FileZilla).
- Space for each distro on the PS4: its disk (you pick the size, from ~6 GB; 16 GB suggested) plus 10 GB always kept free. Or a USB drive of 8 GB+.
- Optional: a DualShock 4 on a USB cable, or a USB keyboard.

Tested on the PS4 Pro (Belize). The original PS4 (Aeolia) works since beta 8. Baikal Slims/Pros are experimental (Linux and display work; USB drives may not be writable yet).

## Install

1. From [Releases](https://github.com/blue0x1/ps4-multiboot/releases), download `bzImage`, `initramfs.cpio.gz`, `bootargs.txt`, a payload (`linux-2048mb.bin`, or `linux-2048mb-gaming.bin` for all 4 GPU engines on a Pro; on firmware 14.02 use the `-14.02` versions), and `ps4-mesa.tar.xz` (optional, for 3D).
2. Name each distro's rootfs `<name>-ps4-rootfs.tar.xz` (or `.tar.gz` / `.tar.bz2`), e.g. `debian-ps4-rootfs.tar.xz`.
3. Over GoldHEN's FTP (port 2121), copy the files — set **Transfer type → Binary** first, or the files get corrupted and Linux won't start ([#18](https://github.com/blue0x1/ps4-multiboot/issues/18)):

   | File | Folder on the PS4 |
   |---|---|
   | `bzImage`, `initramfs.cpio.gz`, `bootargs.txt` | `/data/linux/boot/` |
   | `<name>-ps4-rootfs.tar.xz` (one per distro), `ps4-mesa.tar.xz` | `/user/home/` |
   | the payload(s) | `/data/payloads/` |

4. Run the payload from GoldHEN's payload menu. On 14.02 the first run can turn the PS4 off — run it again.

   > After the payload starts, the TV can show **"No signal" or black for 1–2 minutes** while Linux starts. This is normal.

5. In the menu, pick a distro → **Install to PS4** or **USB drive**. For the PS4, choose the disk size (it can't be resized later). Install takes a few minutes for a minimal distro, 10–15 for a full desktop.

## Distros

Any x86_64 (amd64) rootfs as `.tar.xz`, `.tar.gz` or `.tar.bz2` works (not ISO files):

- **With a desktop** — e.g. [ps4linux.com/downloads](https://ps4linux.com/downloads/). Boots straight to a desktop.
- **Minimal** — official rootfs archives, e.g. [images.linuxcontainers.org](https://images.linuxcontainers.org/images/) (`<distro>/<version>/amd64/default/<date>/rootfs.tar.xz`). Text login; add a desktop yourself, then reboot:

  ```bash
  sudo apt install xfce4 lightdm          # Debian/Ubuntu
  sudo dnf install @xfce-desktop-environment && sudo systemctl set-default graphical.target   # Fedora
  sudo pacman -S xfce4 lightdm lightdm-gtk-greeter && sudo systemctl enable lightdm   # Arch
  ```

**Login:** the archive's own user if it has one, otherwise user `<name>` / password `<name>` (root the same). Change both with `passwd` and `sudo passwd root`.

The installer adds the PS4 kernel modules and firmware, the HDMI fix, X display settings, 3D graphics (if `ps4-mesa.tar.xz` is present) and a login — all from `initramfs.cpio.gz`.

## 3D graphics

The standard Mesa in distros doesn't know the PS4 GPU, so distros draw in software. `ps4-mesa.tar.xz` is Mesa patched for the PS4 GPU — OpenGL 4.5, Vulkan 1.3, accelerated desktop. It installs into `/opt/ps4-mesa` and leaves the distro's own Mesa alone. Needs glibc 2.38+ (current distros have it).

- **New installs:** put `ps4-mesa.tar.xz` in `/user/home/` once; every distro installed after gets it.
- **Already installed:** copy it in, then `sudo tar -xJf ps4-mesa.tar.xz -C / && sudo /opt/ps4-mesa/bin/ps4-mesa-enable`, reboot.
- Check with `/opt/ps4-mesa/bin/ps4-mesa-check`; undo with `ps4-mesa-enable --undo`.

**Gaming payload:** the PS4 Pro normally runs only 2 of its 4 GPU shader engines. `linux-2048mb-gaming.bin` switches all 4 on first (~2× the GPU power) — use it for games and emulators. Use the normal payload if a system shows a black screen or freezes with it.

## Wi-Fi

A network cable needs no setup. For Wi-Fi (distros with NetworkManager):

```bash
sudo nmcli con add type wifi con-name home-wifi ifname wlan0 ssid "YOUR_WIFI" wifi-sec.key-mgmt wpa-psk wifi-sec.psk "YOUR_PASSWORD"
sudo nmcli con up home-wifi
```

If it won't connect, turn off MAC randomization (the PS4 chip often fails with it) and try again:

```bash
printf '[device]\nwifi.scan-rand-mac-address=no\n\n[connection]\nwifi.cloned-mac-address=preserve\n' | sudo tee /etc/NetworkManager/conf.d/90-ps4-wifi.conf
sudo systemctl restart NetworkManager
```

## Manage distros

- **Add:** copy its `<name>-ps4-rootfs.tar.xz` to `/user/home/`.
- **Reinstall:** delete `/user/home/<name>-ps4.img`.
- **Remove:** delete that `.img` and its rootfs archive.

## Troubleshooting

<details>
<summary><b>Black screen or "No signal" when the desktop starts</b></summary>

The boot screen shows, then the screen goes black when the desktop starts ([#13](https://github.com/blue0x1/ps4-multiboot/issues/13), [#30](https://github.com/blue0x1/ps4-multiboot/issues/30)): the desktop picked a mode the PS4's HDMI chip can't send (e.g. 1080p 120 Hz). Force plain 1080p 60 Hz (fix from [@cabezon8705](https://github.com/cabezon8705) in [#30](https://github.com/blue0x1/ps4-multiboot/issues/30#issuecomment-7400136508)):

1. When the screen is black, press **Ctrl+Alt+F3** on a USB keyboard and log in.
2. Find the VT X runs on (`vt1`/`vt2`): `ps aux | grep Xorg`
3. Set the mode (switch to X's VT first, here VT 2; output is usually `HDMI-1`):
   ```bash
   sudo -s
   export DISPLAY=:0 XAUTHORITY=$(ls /run/sddm/xauth_* | head -1)
   chvt 2 && sleep 1 && xrandr --newmode "1080p60" 148.50 1920 2008 2052 2200 1080 1084 1089 1125 +hsync +vsync && xrandr --addmode HDMI-1 "1080p60" && xrandr --output HDMI-1 --mode "1080p60"
   ```
4. If the picture returns, make it permanent in `/etc/X11/xorg.conf.d/10-ps4-hdmi.conf`:
   ```
   Section "Monitor"
       Identifier "PS4Monitor"
       Modeline "1080p60" 148.50 1920 2008 2052 2200 1080 1084 1089 1125 +hsync +vsync
       Option "PreferredMode" "1080p60"
   EndSection
   Section "Device"
       Identifier "PS4GPU"
       Driver "modesetting"
       Option "Monitor-HDMI-1" "PS4Monitor"
   EndSection
   ```
5. Reboot.

</details>

## Build from source

Needs a Linux PC with Docker, git, make and ~30 GB free.

```bash
make kernel initramfs        # PS4 kernel and the boot menu
make mesa                    # out/ps4-mesa.tar.xz
make payload LOADER=<file> [LOADER_1402=<file>]   # the payloads, from the original Linux loader
make ps4-files               # copies the PS4 files into ps4-files/
```

`make rootfs DISTRO=<name>` builds a desktop rootfs from a folder in `config/`.

Options in `bootargs.txt`:

| Option | Effect |
|---|---|
| `ps4_default=<name>` | Card selected when the menu opens |
| `ps4_root=LABEL=…` / `UUID=…` / `/dev/…` | Boot this root directly, no menu |
| `ps4_disk_size=24G` | Size of a new PS4 disk without asking |
| `ps4_rescue` | Open a shell before anything else |
| `quiet loglevel=1` | No kernel text while starting (default; remove to see boot messages) |
| `amdgpu.gttsize=5120 ttm.pages_limit=1310720` | Lets the GPU use up to 5 GB of system RAM (default; large EmuFive games need it) |
| `crashkernel=32M@512M` | Reserves 32 MB for Windows for PS4 (default) |

## Credits

- [Strawberry](https://gitlab.com/rmuxnet/linux) by rmuxnet (`ps4/7.3.3`): the PS4 Linux kernel.
- [Mesa](https://mesa3d.org/): the 3D bundle, with the patches in `patches/mesa/`.
- [GoldHEN](https://github.com/GoldHEN/GoldHEN): jailbreak, FTP server and payload loader.
- [ps4-payload-sdk](https://github.com/Scene-Collective/ps4-payload-sdk) (Scene Collective) and the community PS4 Linux loader inside `linux-2048mb.bin`.
- [WebKitty](https://github.com/ArabPixel/WebKitty) by ArabPixel: the 14.02 loader.
- [BusyBox](https://busybox.net/), [cryptsetup](https://gitlab.com/cryptsetup/cryptsetup), [e2fsprogs](https://e2fsprogs.sourceforge.net/), [XZ Utils](https://tukaani.org/xz/), [stb](https://github.com/nothings/stb).

## Support

BTC: `bc1qurykr6wjwsajpatrsyhmvutz3xy526jumncm4l`

## License

Copyright (C) 2026 [Chokri Hammedi (blue0x1)](https://github.com/blue0x1). GPL-2.0 (see `LICENSE`); `initramfs/stb_image.h` is public domain / MIT. Release files also contain the Linux kernel, BusyBox, XZ Utils and distro packages under their own licenses. Distro names and logos are trademarks of their owners.
