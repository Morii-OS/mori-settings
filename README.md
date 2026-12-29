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

Nothing here carries another licence, and since 1.4 there is no artwork to carry one.
Settings used to install `src/images/mori-bloom.svg`, a copy of a copy: the bloom in that
file was drawn to a written description in another repository, then copied in here, and it
declared that repository's GPL-3.0-or-later on a page of an otherwise BSD-3-Clause program.
The About page now asks `cutefish::ui::branding` for the master, which
[`mori-toolkit`](https://github.com/Morii-OS/mori-toolkit/tree/main/data/brand) installs
with the desktop, and Settings ships no image of the mark at all - so the page draws the
same measured artwork the menu bar, the login screen and the boot splash draw, in the ink
this theme's ground needs, and a licence question about the mark is a question about one
directory rather than four.

The upstream eye logo the picture replaced - the mark of the desktop Mori derives from - is
gone from the installed tree. What Settings does ship under `src/images/` is its own icons
for its own controls.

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

**Status.** Mori CI builds it and runs its 213 tests on every push and pull request. Mori publishes no download yet - no APT repository, no signing key of its own, no ISO to install from - so the way to use it is to build it from source.

**Contributing.** [How to send a change](https://github.com/Morii-OS/.github/blob/main/CONTRIBUTING.md) - [build guide](https://github.com/Morii-OS/mori-os/blob/main/docs/building.md) - [where to ask](https://github.com/Morii-OS/.github/blob/main/SUPPORT.md)
