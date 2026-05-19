## ESP32-C6 Docs App

A self-hosted document editor that runs entirely on an ESP32-C6. It serves a web app over WiFi, stores documents on a LittleFS partition, and handles WiFi provisioning via a built-in setup page.

<img width="1669" height="456" alt="image" src="https://github.com/user-attachments/assets/61c9ed92-5d83-43db-a9d0-f57a49eb8a70" />

---

### Start the ESP-IDF Docker Environment

```bash
docker run --rm -it --device=/dev/ttyACM0 -v $(pwd):/project -w /project -u $(id -u) -e HOME=/tmp --group-add $(getent group uucp | cut -d: -f3) espressif/idf:v6.0.1
```

| Option | Explanation |
|--------|-------------|
| `--rm` | Remove the container when it exits |
| `-it` | Interactive terminal (keep stdin open and allocate a TTY) |
| `--device=/dev/ttyACM0` | Pass the ESP32 USB device into the container |
| `-v $(pwd):/project` | Mount the current directory as `/project` inside the container |
| `-w /project` | Set the working directory inside the container to `/project` |
| `-u $(id -u)` | Run as your host user ID so files aren't created as root |
| `-e HOME=/tmp` | Set HOME to `/tmp` since your user has no home directory inside the container |
| `--group-add $(getent group uucp \| cut -d: -f3)` | Add the `uucp` group GID to your user inside the container so it can access the serial device |
| `espressif/idf:v6.0.1` | The ESP-IDF Docker image version |

---

### Build, Flash and Monitor

```bash
idf.py set-target esp32c6   # only needed once, or when switching chips

idf.py build
idf.py flash monitor
```

Press `Ctrl+]` to exit the monitor.

---

### Project Structure

```
main/
├── main.c                    Boot logic — provisions or starts the web app
├── nvs_storage/              Read/write WiFi credentials to NVS flash
├── wifi/                     WiFi init, STA mode (connect), AP mode (hotspot)
├── http_server/              HTTP server wrapper (start, stop, register routes)
├── provisioning/             First-run WiFi setup page served over AP mode
├── storage/                  LittleFS mount and document CRUD (JSON files)
└── web_app/
    ├── web_app.c             REST API route handlers
    └── index.html            Single-page app (embedded in firmware)
```

---

### Partition Table

| Name | Type | Offset | Size | Purpose |
|------|------|--------|------|---------|
| `nvs` | data/nvs | 0x9000 | 28 KB | WiFi credentials and settings |
| `factory` | app/factory | 0x10000 | 1 MB | Firmware and embedded web assets |
| `storage` | data/spiffs | 0x110000 | ~3 MB | User documents (LittleFS) |

<img width="1335" height="745" alt="image" src="https://github.com/user-attachments/assets/32b55ae2-cff4-46bd-bf74-76b6d49abd82" />

---

### First Run — WiFi Setup

On first boot the device has no WiFi credentials, so it starts in Access Point mode:

1. Connect your phone or laptop to the WiFi network **`ESP32-Setup`**
2. Open a browser and go to `192.168.4.1`
3. Enter your home WiFi SSID and password and click **Connect**
4. The device saves the credentials to NVS, reboots, and joins your network
5. Your device's IP address is printed to the serial monitor (e.g. `192.168.1.228`)

If the device fails to connect with stored credentials it falls back to provisioning mode automatically.

> Reflashing does **not** wipe NVS — your WiFi credentials survive a normal `idf.py flash`.  
> To reset credentials, run `idf.py erase-flash` before flashing.

---

### Using the App

Open a browser and navigate to the device's IP address (shown in the serial monitor).

| Action | How |
|--------|-----|
| Create a document | Click **+ New document**, enter a title, write content, click **Save** |
| Open a document | Click its title in the left sidebar |
| Save | Click **Save** or press `Ctrl+S` / `Cmd+S` |
| Delete a document | Clear all content, then click the **×** button that appears on hover in the sidebar |

Documents are stored as plain text. The sidebar shows documents sorted by most recently modified.
