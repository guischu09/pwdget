# pwdg

Prints the current working directory and copies it to the X11 clipboard.

## Install

```sh
./install.sh
```

Installs to `~/.local/bin/pwdg`. Override with `PREFIX=/usr/local/bin ./install.sh` (will prompt for sudo if the destination isn't writable).

Supported architectures: `amd64`, `arm64` (Linux, X11).

## Usage

```sh
pwdg
```

Prints the cwd to stdout and places it on the clipboard. The clipboard owner stays alive in the background until another app takes ownership.

## Build from source

Requires Docker with buildx.

```sh
./build.sh
```

Produces binaries in `dist/`.

## License

See [LICENSE](LICENSE).
