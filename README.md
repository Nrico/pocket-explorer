![Pocket Explorer: the board with a creature on its screen, next to the page it opens on a phone](images/hero.png)

# Pocket Explorer

Nine travel tools on a LOLIN S3 Mini Pro. Find Wi-Fi and Bluetooth signals, turn off a TV, share the hotel Wi-Fi, keep notes that work offline, and collect the creatures living in the radio waves around you.

**Every tool works from the board's own screen and buttons. Your phone makes it bigger:** join the board's Wi-Fi, open a page in the phone's browser, and you get lists, settings, typing and a wide world to wander. There's no app to install and no internet needed.

### [Try it and install it](https://nrico.github.io/pocket-explorer/)

The page runs both phone screens with made-up signals, so you can look around before you have a board. Installing needs Chrome or Edge on a computer.

## What each tool does, and where

| Tool | On the board alone | With your phone |
|---|---|---|
| **Wi-Fi explorer** | Browse networks and follow one signal as you walk | Sort and filter the list, see crowded channels, check which networks are open |
| **BLE explorer** | Browse Bluetooth gadgets and follow one to find it | Name your own devices, see what they announce, watch a live signal graph |
| **IR remote** | Send a TV or appliance command | Type in addresses, ranges of commands or your own pulse patterns |
| **Travel connection** | Join a saved hotel or cafe Wi-Fi and share it | Set up the eight saved networks, open the hotel's login page, check the connection |
| **Device info** | Shows the Wi-Fi name and key for your phone | Choose your radio region |
| **Phone remote** | Play, pause, skip, change the volume or press the camera shutter | Your phone is what it controls. Pair it once in Bluetooth settings |
| **Trip journal** | Save a snapshot of the signals around you | Name each stop, then download the journal |
| **Offline notes** | Shows the address to open | Write and read your notes. This one needs the phone |
| **Radio World** | Meet, collect and battle the creatures | A wider world to wander, with every creature's details |

<p>
<img src="installer/pics/home.png" width="128" alt="The list of tools">
<img src="installer/pics/wifi.png" width="128" alt="Wi-Fi explorer">
<img src="installer/pics/ble.png" width="128" alt="BLE explorer">
<img src="installer/pics/ir.png" width="128" alt="IR remote">
<img src="installer/pics/travel.png" width="128" alt="Travel connection">
<img src="installer/pics/journal.png" width="128" alt="Trip journal">
</p>

## Connect your phone

1. On the board, open **Device info**. It shows a Wi-Fi name such as `Pocket-1a2b`, and a key that only your board has.
2. Join that Wi-Fi on your phone, with the key as the password. If the phone says there's no internet, stay connected.
3. Open `http://192.168.4.1` for the dashboard, or `http://192.168.4.1/world` for the creatures.

The board's own Wi-Fi is the only way in. Someone on the hotel network can't open your dashboard, even while the board is connected to it.

**Buttons:** the outer two move up and down, the middle one selects. Hold the middle button to go back. Turn the board and the picture turns with it.

## Radio World

Every Wi-Fi network and Bluetooth gadget nearby becomes a creature. A router is a golem, a printer is an imp. There are 45 kinds to find.

<p>
<img src="installer/pics/world.png" width="128" alt="Touring the creatures">
<img src="installer/pics/crowd.png" width="128" alt="The crowd from above">
<img src="installer/pics/card.png" width="128" alt="A creature card">
<img src="installer/pics/radar.png" width="128" alt="Hunting by signal">
<img src="installer/pics/dex.png" width="128" alt="The collection">
<img src="installer/pics/battle.png" width="128" alt="A battle">
</p>

## What it listens to

It reads what nearby devices already announce to everyone: names, signal strength, and how many packets went by. It doesn't read messages, join networks by itself, crack passwords or interfere with anyone. Your notes, journal and saved Wi-Fi passwords stay on the board and nowhere else. They aren't encrypted, so look after it as you would a notebook. Some places have rules about radios, planes above all. Follow them.

**Not tried yet:** a real hotel login page, sharing internet with several phones at once, and the range of the infrared remote.

## The board

It runs on the LOLIN S3 Mini Pro, a small ESP32-S3 board with its own screen, three buttons, a light, a motion sensor and an infrared transmitter. There's nothing to wire. The maker has a page with [specs and pins](https://www.wemos.cc/en/latest/s3/s3_mini_pro.html), a [schematic](https://www.wemos.cc/en/latest/_static/files/sch_s3_mini_pro_v1.0.0.pdf) and [dimensions](https://www.wemos.cc/en/latest/_static/files/dim_s3_mini_pro_v1.0.0.pdf).

**Where to buy it:** [LOLIN on AliExpress](https://www.aliexpress.com/item/3256807173247391.html) (the maker's own "Buy it" link), [Bits4Bots on Tindie](https://www.tindie.com/products/bits4bots/s3-mini-pro-v100-lolin-wifi-bluetooth-iot/) or [HiTechChain](https://hitechchain.se/en/startsida/s3-mini-pro-v100-lolin-wifi-bluetooth-iot-board-based-esp32-s3fh4r2-tft-imu) in Sweden.

## Put it on your board

1. Plug the board into a computer with a USB-C cable that carries data. [Open the installer](https://nrico.github.io/pocket-explorer/) in Chrome or Edge and press **Install**.
2. Choose **USB JTAG/serial debug unit** in the browser's list and press **Connect**. The install takes about a minute.
3. The list of nine tools appears. If the board shows a test card first, press any button on it while the card has **no red edge**.

These boards are sold with more than one kind of screen, and they look alike. The kind Pocket Explorer was made on is recognized by itself. On any other you get test cards, and the wrong ones are black, scrambled or have a thin red edge. The board remembers your choice. To choose again, hold the right button while you plug the board in. Only the first kind has been tried on a real board with this project, so if none of the cards looks right, please open an issue.

Installing replaces whatever is on the board now. The page checks that it's the right kind of board first, and asks before replacing anything it doesn't recognize.

| If this happens | Do this |
|---|---|
| The board isn't in the list | Try another cable. Then unplug the board, hold the **left button** while you plug it back in, let go and press Install again. Afterwards, unplug it and plug it in once more. |
| "Another program is using the board" | Close any serial monitor or other tab that's connected to it. |
| The install stopped partway | Press Try again. An unfinished install can't harm the board. |
| The screen stays black | Unplug the board and plug it back in. |

## Build it yourself

With [PlatformIO](https://platformio.org/install/cli) and the board plugged in:

```bash
pio run -t upload
```

| Folder | What's in it |
|---|---|
| `src/` | The firmware. `page.h` and `world.h` are the two phone pages |
| `tests/` | Checks that run on a computer, without a board |
| `installer/` | The installer page's source. `python3 installer/build.py --compile` rebuilds `docs/` |
| `docs/` | The finished page, served by GitHub Pages |

## License

The code is under the [MIT license](LICENSE). Other people's open-source work is listed in [THIRD-PARTY.md](THIRD-PARTY.md). This is a hobby project and isn't connected with WEMOS or LOLIN.
