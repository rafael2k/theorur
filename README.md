# Theorur

Theorur is a GTK 4 desktop application for streaming live video and audio to
Icecast. You can preview a camera, record locally, or save a copy while
broadcasting. GStreamer handles capture and encoding.

[Download 0.7.0](https://github.com/rafael2k/theorur/releases/download/v0.7.0/theorur-0.7.0.tar.gz) ·
[Release notes](https://github.com/rafael2k/theorur/releases/tag/v0.7.0) ·
[Guia em português](documentation/README.pt_BR) ·
[Report an issue](https://github.com/rafael2k/theorur/issues)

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

On **Output**, choose the format and bitrates. Both formats use Vorbis audio.

| Format | Video codec | Example mount point |
| --- | --- | --- |
| Ogg | Theora | `/live.ogv` |
| WebM | VP8 | `/live.webm` |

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
on **Output**. The menu grays out rates that Vorbis cannot encode at your
selected bitrate and channel count. You can also type a rate in Hz.

For **32 kbit/s stereo**, choose **24000 Hz**. If you need **48000 Hz**,
try **96 kbit/s stereo**. Open **Details** to review errors and connection
status.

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

Theorur uses Autotools, GTK 4.10+, GLib 2.74+, GStreamer 1.18+, libvorbis,
and libshout 2.4.5+. ALSA development headers enable discovery of named
ALSA devices.

### Debian 13 dependencies

```sh
sudo apt install build-essential autoconf automake pkg-config gettext \
    libgtk-4-dev libgstreamer1.0-dev libvorbis-dev libasound2-dev libshout-dev \
    gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-x gstreamer1.0-alsa
```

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

To install under `/usr/local`, run `sudo make install`. For packaging,
configure with `./configure --prefix=/usr` and stage the installation with
`make install DESTDIR="$PWD/stage"`.

See the [English guide](documentation/README.en) for experimental capture
inputs and Slackware packaging, or read the [changelog](documentation/CHANGES).

## License

Theorur was written by Rafael Diniz and is distributed under the
[GNU General Public License, version 3 or later](LICENSE).
