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

One menu to install and boot Linux on a jailbroken PS4, all from the controller. Copy any x86_64 distro's rootfs to the PS4 and it appears in the menu, ready to install. No PC tools or partitioning, and the PS4 system software is never touched.

By **[Chokri Hammedi (blue0x1)](https://github.com/blue0x1)**. Based on [Kali Linux for PS4](https://github.com/blue0x1/kali-ps4).

![The boot menu](docs/screenshots/menu.png)

## Requirements

- A jailbroken PS4 with **GoldHEN**, firmware 5.05–14.02 (the payload finds the firmware and southbridge itself).
- A PC with an FTP client (e.g. FileZilla).
- Space per distro: its disk (you pick the size, ~6 GB+, 16 GB suggested) plus 10 GB kept free. Or a USB drive of 8 GB+.
- Optional: a DualShock 4 on USB, or a USB keyboard.

Tested on the PS4 Pro (Belize). Original PS4 (Aeolia) works since beta 8. Baikal Slims/Pros are experimental.

## Install

1. From [Releases](https://github.com/blue0x1/ps4-multiboot/releases): `bzImage`, `initramfs.cpio.gz`, `bootargs.txt`, a payload (`linux-2048mb.bin`, or `-gaming` for all 4 GPU engines on a Pro; on 14.02 use the `-14.02` versions), and `ps4-mesa.tar.xz` (optional, for 3D).
2. Name each rootfs `<name>-ps4-rootfs.tar.xz` (or `.tar.gz` / `.tar.bz2`), e.g. `debian-ps4-rootfs.tar.xz`.
3. Over GoldHEN's FTP (port 2121), set **Transfer type → Binary** first (ASCII corrupts the files), then copy:

   | File | Folder |
   |---|---|
   | `bzImage`, `initramfs.cpio.gz`, `bootargs.txt` | `/data/linux/boot/` |
   | `<name>-ps4-rootfs.tar.xz`, `ps4-mesa.tar.xz` | `/user/home/` |
   | the payload(s) | `/data/payloads/` |

4. Run the payload from GoldHEN. On 14.02 the first run can turn the PS4 off; run it again.

   > The TV can show **"No signal" or black for 1–2 minutes** while Linux starts. Normal.

5. In the menu, pick a distro → **Install to PS4** or **USB drive**. For the PS4, choose the disk size (not resizable later).

## Distros

Any x86_64 rootfs as `.tar.xz`, `.tar.gz` or `.tar.bz2` (not ISO):

- **With a desktop:** e.g. [ps4linux.com/downloads](https://ps4linux.com/downloads/). Boots to a desktop.
- **Minimal:** e.g. [images.linuxcontainers.org](https://images.linuxcontainers.org/images/) (`<distro>/<version>/amd64/default/<date>/rootfs.tar.xz`). Text login; add a desktop, then reboot:

  ```bash
  sudo apt install xfce4 lightdm          # Debian/Ubuntu
  sudo dnf install @xfce-desktop-environment && sudo systemctl set-default graphical.target   # Fedora
  sudo pacman -S xfce4 lightdm lightdm-gtk-greeter && sudo systemctl enable lightdm   # Arch
  ```

**Login:** the archive's own user, or user `<name>` / password `<name>` (root the same). Change both with `passwd` and `sudo passwd root`.

## 3D graphics

`ps4-mesa.tar.xz` is Mesa patched for the PS4 GPU (OpenGL 4.5, Vulkan 1.3, accelerated desktop); needs glibc 2.38+. Put it in `/user/home/` once and every new install gets it. For a distro already installed:

```bash
sudo tar -xJf ps4-mesa.tar.xz -C / && sudo /opt/ps4-mesa/bin/ps4-mesa-enable   # reboot after
```

**Gaming payload:** the PS4 Pro normally runs only 2 of its 4 GPU engines. `linux-2048mb-gaming.bin` switches all 4 on (~2× power). Use it for games and emulators; use the normal payload if a system shows a black screen with it.

## Wi-Fi

A cable needs no setup. For Wi-Fi (NetworkManager):

```bash
sudo nmcli con add type wifi con-name home-wifi ifname wlan0 ssid "YOUR_WIFI" wifi-sec.key-mgmt wpa-psk wifi-sec.psk "YOUR_PASSWORD"
sudo nmcli con up home-wifi
```

If it won't connect, turn off MAC randomization and retry:

```bash
printf '[device]\nwifi.scan-rand-mac-address=no\n\n[connection]\nwifi.cloned-mac-address=preserve\n' | sudo tee /etc/NetworkManager/conf.d/90-ps4-wifi.conf
sudo systemctl restart NetworkManager
```

## Manage distros

Add: copy its rootfs to `/user/home/`. Reinstall: delete `/user/home/<name>-ps4.img`. Remove: delete that `.img` and its rootfs.

## Troubleshooting

<details>
<summary><b>Black screen or "No signal" when the desktop starts</b></summary>

The desktop picked a mode the PS4's HDMI chip can't send (e.g. 1080p 120 Hz). Force 1080p 60 Hz (fix from [@cabezon8705](https://github.com/cabezon8705), [#30](https://github.com/blue0x1/ps4-multiboot/issues/30#issuecomment-7400136508)):

1. When black, press **Ctrl+Alt+F3** and log in.
2. Find the VT X runs on: `ps aux | grep Xorg` (here VT 2; output usually `HDMI-1`).
3. ```bash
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

Needs Docker, git, make and ~30 GB free.

```bash
make kernel initramfs        # PS4 kernel and the boot menu
make mesa                    # out/ps4-mesa.tar.xz
make payload LOADER=<file> [LOADER_1402=<file>]
make ps4-files               # copies the PS4 files into ps4-files/
```

`bootargs.txt` options: `ps4_default=<name>` (card selected at start), `ps4_root=…` (boot a root directly, no menu), `ps4_disk_size=24G` (new-disk size without asking), `ps4_rescue` (a shell first), `quiet loglevel=1` (no kernel text), `amdgpu.gttsize=5120 ttm.pages_limit=1310720` (GPU can use 5 GB system RAM), `crashkernel=32M@512M` (for Windows for PS4).

## Support

BTC: `bc1qurykr6wjwsajpatrsyhmvutz3xy526jumncm4l`

## License

GPL-2.0 (see `LICENSE`). Copyright (C) 2026 [Chokri Hammedi (blue0x1)](https://github.com/blue0x1). Release files also contain the Linux kernel, GoldHEN, Mesa, BusyBox and distro packages under their own licenses; distro names and logos are their owners' trademarks.
