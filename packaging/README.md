# Linux packages

CI builds PuddleJumper on every push to `main` and publishes package
repositories as the assets of GitHub releases. Your package manager reads a
release like any other repository, and `apt upgrade`, `dnf upgrade` or
`pacman -Syu` pick up each push.

| Distribution | Repository | Built by |
|---|---|---|
| Arch Linux | release `arch-x86_64` | [arch/](arch/README.md), `.github/workflows/arch.yml` |
| Ubuntu 26.04 LTS | release `deb-ubuntu-26.04` | `deb/build.sh`, `.github/workflows/linux.yml` |
| Fedora (current) | releases `repodata` and `rpm-x86_64` | `rpm/build.sh`, `.github/workflows/linux.yml` |

Each package is built against its release's libraries (Qt 6.5 or later is
needed, so Ubuntu 24.04, which has Qt 6.4, has none). All of them are signed
with the key `undefinedopcode packages`, fingerprint
`5C92C7FD64DAB8EFD20667A0F456F750ECB36FB4`. atlantis has repositories of
its own, set up the same way.

## Ubuntu 26.04

```sh
sudo curl -fsSLo /etc/apt/keyrings/undefinedopcode.asc \
  https://github.com/undefinedopcode/puddlejumper/releases/download/deb-ubuntu-26.04/puddlejumper.asc
gpg --show-keys /etc/apt/keyrings/undefinedopcode.asc   # check the fingerprint
echo 'deb [signed-by=/etc/apt/keyrings/undefinedopcode.asc] https://github.com/undefinedopcode/puddlejumper/releases/download/deb-ubuntu-26.04 ./' \
  | sudo tee /etc/apt/sources.list.d/puddlejumper.list
sudo apt update && sudo apt install puddlejumper
```

It's a flat repository (the `./` in the line): the release holds the `.deb`,
`Packages` and the signed `InRelease`, with no folders.

## Fedora

```sh
sudo dnf config-manager addrepo \
  --from-repofile=https://github.com/undefinedopcode/puddlejumper/releases/download/repodata/puddlejumper.repo
sudo dnf install puddlejumper
```

dnf asks to import the key the first time; check that it shows the
fingerprint above. Both the repository metadata (`repo_gpgcheck`) and the
package (`gpgcheck`) are checked.

dnf always looks for `BASEURL/repodata/repomd.xml`, and release assets can't
be in folders. So the base is the releases' download address
(`…/releases/download/`), the release `repodata` holds the metadata, and the
metadata names the package as `rpm-x86_64/NAME.rpm`, an asset of the
release `rpm-x86_64`.

## Building them yourself

In a container of the distribution (CI does the same):

```sh
# Ubuntu 26.04
apt-get install $(grep -v '^#' packaging/deb/build-deps)
packaging/deb/build.sh /tmp/deb            # the .deb and the apt index

# Fedora
dnf install rpm-build rpm-sign createrepo_c
dnf builddep -D 'pj_version 0' -D "pj_root $PWD" packaging/rpm/puddlejumper.spec
packaging/rpm/build.sh /tmp/rpm            # rpm-x86_64/ and repodata/
```

With `GPG_KEY` set to a key in gpg's keyring, the packages and indexes are
signed. The version is the one the Arch package has
(`packaging/linux/version.sh`): `0.2.0.r812.gabcdef0`. It has no `+` or `~`,
because GitHub renames assets that contain them.
