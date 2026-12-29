# Mori Settings

The system settings application of the Mori desktop: display, sound, power, network, accounts, date and time, language, keyboard, mouse and touchpad, desktop appearance and default applications - the front end of the services in `mori-core`.

<img src="screenshots/settings.png" alt="Mori Settings" width="937">

*Inherited reference capture, not a Mori OS screenshot: the image holds only the application window, with no Cutefish name in it, while the decoration and the wallpaper thumbnails inside it are upstream's. Mori's own captures come once
the Mori session boots - see [screenshots/README.md](screenshots/README.md).*

## Dependencies

Settings is built on [cutefish-toolkit](https://github.com/cutefishos/cutefish-toolkit)
and the clients of [cutefish-framework](https://github.com/cutefishos/cutefish-framework);
install those first.

Arch/Manjaro Dependencies:

```shell
sudo pacman -S cmake pkgconf icu libxcrypt fontconfig libxcursor libxkbcommon expat systemd-libs
```

Debian/Ubuntu Dependencies:

```shell
sudo apt install cmake pkg-config libicu-dev libcrypt-dev libfontconfig-dev libxcursor-dev libxkbcommon-dev libexpat1-dev libsystemd-dev
```

## Build

```shell
mkdir build
cd build
cmake -DCMAKE_INSTALL_PREFIX:PATH=/usr ..
make
sudo make install
```

## License

BSD-3-Clause; see [LICENSE](LICENSE).

One file is not. `src/images/mori-bloom.svg` - the Mori Bloom the About page shows - is the
artwork master from
[`mori-boot-theme`](https://github.com/Morii-OS/mori-boot-theme/blob/main/artwork/svg/mori-bloom.svg),
copied unchanged, and it carries that repository's GPL-3.0-or-later licence with it. The
bloom is original to Mori OS and is drawn from the written description of the symbol in
[`mori-os`](https://github.com/Morii-OS/mori-os)'s `PROJECT_VISION.md`; it is not derived
from any third-party image. The copy here is byte-identical to the master so the mark cannot
drift from the one the boot splash and the boot menu draw, which is also why a change to it
belongs in `mori-boot-theme` rather than in this repository. The upstream eye logo this
picture replaced - the mark of the desktop Mori derives from - is no longer installed by
Settings.

## Part of Mori OS

Mori OS is a personal Linux distribution for people at home on a Mac. Its desktop
is derived from the [Cutefish](https://github.com/cutefishos) desktop, and this
repository is Mori's copy of
[`cutefishos/settings`](https://github.com/cutefishos/settings).

**What stays upstream's name, and why.** The code keeps the names it was written with: `cutefish_*` libraries and CMake targets, `org.cutefish.*` D-Bus services, Debian package names, desktop-entry identifiers. They are the interface other software already uses, so renaming them would break machines rather than make a point. The product name a person sees — the session, the menus, the about box, the ISO — is Mori's.

**Provenance.** No commit was rewritten and no licence header was changed during
the migration, so `git log` and `git blame` in this repository still name the
original authors. The licence terms of each component and the record of what Mori
is built on live in
[`mori-os`](https://github.com/Morii-OS/mori-os) — see
[docs/architecture.md](https://github.com/Morii-OS/mori-os/blob/main/docs/architecture.md)
for how the pieces fit.

**Build.** This repository is compiled and tested by Mori's own continuous
integration, the reusable workflows in
[`Morii-OS/.github`](https://github.com/Morii-OS/.github), against Mori sources on
every push and pull request.

**Status.** Mori CI builds it and runs its 178 tests on every push and pull request. Mori publishes no download yet - no APT repository, no signing key of its own, no ISO to install from - so the way to use it is to build it from source.

**Contributing.** [How to send a change](https://github.com/Morii-OS/.github/blob/main/CONTRIBUTING.md) - [build guide](https://github.com/Morii-OS/mori-os/blob/main/docs/building.md) - [where to ask](https://github.com/Morii-OS/.github/blob/main/SUPPORT.md)
