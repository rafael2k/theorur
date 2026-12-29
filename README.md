# Theorur

Theorur streams live video and audio to Icecast from a GTK 4 desktop app
or the terminal. Both use GStreamer to capture, encode and record.
You can record locally or save a copy while broadcasting.

[Download 0.7.0](https://github.com/rafael2k/theorur/releases/download/v0.7.0/theorur-0.7.0.tar.gz) ·
[Release notes](https://github.com/rafael2k/theorur/releases/tag/v0.7.0) ·
[Guia em português](documentation/README.pt_BR) ·
[Report an issue](https://github.com/rafael2k/theorur/issues)

The command-line app and the AV1, Opus, VVC and AAC options are available
when [building from Git](#from-git). The 0.7.0 release predates these features.

## Run from the terminal

After building, record ten seconds of test video with stereo Opus audio.
This works without a display, camera, microphone or server.

```sh
./theorur-cli --input test --format av1 --audio-bitrate 32 --sample-rate 48000 \
    --record demo.webm --duration 10
```

List camera and microphone IDs with `./theorur-cli --list-devices`.
To stream a camera with PulseAudio, put the source password on one line
in a private file and use the TLS port supplied by your Icecast operator.

```sh
./theorur-cli --input pulse --video-device /dev/video0 --audio-device default \
    --format av1 --server radio.example.org --port 8443 --mount /live.webm \
    --tls --username source --password-file "$HOME/.icecast-source" --reconnect
```

You can also run a saved desktop profile. Options override the profile for
this run. Preview stays off unless you add `--preview`.

```sh
./theorur-cli studio.cfg
./theorur-cli studio.cfg --local --format webm --record rehearsal.webm --duration 30
```

Press **Ctrl+C** or send **SIGTERM** to finish the recording. Run
`./theorur-cli --help` for all options. Use a new filename for each take
or add `--timestamp`.

## Try it locally

After [building Theorur](#build-and-install), you can make a first recording
without a camera, microphone, or Icecast server.

1. Leave **Icecast → Server** empty.
2. On **Capture**, select **Test** and enable **Show preview**.
3. On **Output**, choose **Ogg/Theora/Vorbis** and enter a new filename such
   as `community-radio.ogv` in **Recording**.
4. Click **Start**. The preview shows a moving ball. Click **Stop** to finish
   the file, then play it back to check the video and audio ticks.

For a preview alone, leave **Recording** empty. To record a new file each
time, enable **Add date and time to filenames**.

![Theorur Output tab with Ogg video at 100 kbit/s, Vorbis audio at 32 kbit/s and 24000 Hz, and a timestamped recording](documentation/output.png)

## Stream to Icecast

On **Capture**, choose V4L2 with PulseAudio, ALSA, or OSS. Use the arrows
beside **Video device** and **Audio device** to list connected devices.
Reopen a list to refresh it, or type a device ID. Switching audio backends
resets the audio device to the system default.

Choose the format on **Output** or pass `--format` to the CLI.
The file extension alone does not select the encoder.

| CLI format | Container | Video | Audio | Example mount point |
| --- | --- | --- | --- | --- |
| `ogg` (default) | Ogg | Theora | Vorbis | `/live.ogv` |
| `webm` | WebM | VP8 | Vorbis | `/live.webm` |
| `av1` | WebM | AV1 | Opus | `/live.webm` |
| `av1-aac` | Matroska | AV1 | AAC | `/live.mkv` |
| `vvc` | Matroska | VVC (H.266) | AAC | `/live.mkv` |

VVC requires a build with VVenC. Encoding can take several seconds to
start and finish. Test playback with your target player before going live.
GStreamer 1.26 with `h266parse` and `avdec_h266` decoded our test recordings.
FFmpeg 7.1 could read the AAC audio but did not recognize the VVC video
in Matroska.

```sh
./theorur-cli --input test --format vvc --size 320x240 --fps 25 \
    --video-bitrate 300 --record demo.mkv --duration 10
```

On **Icecast**, enter the connection details supplied by your server operator.

| Setting | What to enter |
| --- | --- |
| Server | A hostname such as `radio.example.org`, without a URL scheme or path |
| Port | The source port for your connection, for example `8000` for HTTP |
| Mount point | The stream path, such as `/live.ogv` |
| Source username | `source` by default, or the username assigned to your mount |
| Source password | The password for publishing to that mount |
| Use TLS (HTTPS) | Enable for direct HTTPS and enter the server’s TLS port |

For TLS, the hostname must match a trusted certificate. If the handshake
fails, Theorur stops the connection. It never falls back to plain HTTP.

Use **Directory** to set the stream name, description, genre, website, and
public listing preference. Click **Start** to broadcast. **Minimize** keeps
the stream running. **Stop** ends it. With **Reconnect automatically**
enabled, Theorur retries errors after five seconds and timestamps recordings.

### Choosing an audio sample rate

Set **Audio channels** on **Capture**, then choose **Audio sample rate (Hz)**
on **Output**. The menu grays out incompatible rates. You can also type
a rate in Hz.

For Vorbis, try **24000 Hz** at **32 kbit/s stereo** or **48000 Hz** at
**96 kbit/s stereo**. Opus accepts 8000, 12000, 16000, 24000 and 48000 Hz.
AAC supports common rates including 44100 and 48000 Hz.

## Profiles and recordings

- **Open** loads saved profiles, including Theorur 0.6 files such as
  `~/.theorur/theorur.cfg`. Older profiles default to username `source` and
  TLS off. Open TLS profiles only in versions that support TLS.
- **Save** writes a profile on request. **Profiles contain the source
  password in plain text.** Keep them private. The [example profile](trial-config.cfg)
  uses a local Icecast server and has an empty password.
- **Recording** saves encoded video and audio. **Raw video (I420)** saves
  headerless video frames and can use disk space quickly. Choose new
  filenames for both. Theorur preserves existing files.

## Build and install

Theorur uses Autotools, GLib 2.74+, GStreamer 1.18+, libvorbis and
libshout 2.4.5+. The desktop app also needs GTK 4.10+. ALSA development
headers enable discovery of named ALSA devices.

### Debian 13 dependencies

```sh
sudo apt install build-essential autoconf automake pkg-config gettext \
    libgtk-4-dev libgstreamer1.0-dev libvorbis-dev libasound2-dev libshout-dev \
    gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad \
    gstreamer1.0-x gstreamer1.0-alsa
```

The bad plugin set supplies `av1enc`, `voaacenc` and `h266parse` on Debian 13.
For VVC, install `libgstreamer-plugins-base1.0-dev` (1.26+) and
`libvvenc-dev` (1.14+) before configuring. VVenC may require a separate
package source. For a CLI-only build you can omit `libgtk-4-dev` and
`gstreamer1.0-x` if you do not need preview.

### From the release archive

Download [theorur-0.7.0.tar.gz](https://github.com/rafael2k/theorur/releases/download/v0.7.0/theorur-0.7.0.tar.gz)
and its [SHA-256 checksum](https://github.com/rafael2k/theorur/releases/download/v0.7.0/theorur-0.7.0.tar.gz.sha256)
into the same directory. This archive includes `configure`.

```sh
sha256sum -c theorur-0.7.0.tar.gz.sha256
tar -xzf theorur-0.7.0.tar.gz
cd theorur-0.7.0
```

### From Git

```sh
git clone https://github.com/rafael2k/theorur.git
cd theorur
autoreconf -fi
```

If you downloaded a GitHub-generated **Source code** archive, run
`autoreconf -fi` in the extracted directory too.

### Compile, test, and run

From either source directory, run

```sh
./configure
make
make check
./theorur
```

From Git, the default build also produces `./theorur-cli`. Use
`./configure --disable-gui` for a CLI-only build and run `./theorur-cli --help`
instead of `./theorur`. VVC is detected automatically. Pass `--enable-vvc`
to require it or `--disable-vvc` to omit it.

To install under `/usr/local`, run `sudo make install`. For packaging,
configure with `./configure --prefix=/usr` and stage the installation with
`make install DESTDIR="$PWD/stage"`.

See the [English guide](documentation/README.en) for experimental capture
inputs and Slackware packaging, or read the [changelog](documentation/CHANGES).

### Build a Debian package

On Debian 13, run these commands from the Git checkout to build and test
the package in one step.

```sh
sudo apt build-dep .
dpkg-buildpackage -us -uc -b
```

The resulting `.deb` files appear in the parent directory. See
`debian/README.source` in the checkout for source package instructions.

## License

Theorur was written by Rafael Diniz and is distributed under the
[GNU General Public License, version 3 or later](LICENSE).
