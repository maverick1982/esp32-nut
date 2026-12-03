---
title: "NUT Client Integration"
type: manual
tags: [user-manual]
---

# NUT Client Integration

Once the board is on your network and reads the UPS, it works like a NUT server (`upsd`) with its driver (`usbhid-ups`, or `nutdrv_qx` for a Q\* UPS). Any NUT client can use it.

## Connection Parameters

- **Host:** the IP address of the board, or its hostname if your network resolves it. The **Network** page shows the address.
- **Port:** `3493`, the standard NUT port.
- **UPS name:** the **UPS Name** of the NUT Server page (default `ups`), not the model of the UPS.
- **Username / Password:** the NUT credentials of the NUT Server page. Reading the data works without them; commands and setting changes need them, and without NUT credentials on the board they are refused for every client (`ERR ACCESS-DENIED`).

Up to **8 NUT clients** can be connected at the same time. Beyond that, a new connection is refused and the System Log shows which addresses hold the connections. A client that disappears without closing its connection frees its slot after about 90 seconds.

When the UPS name or the NUT credentials change, or a board with a W5500 switches between cable and Wi-Fi, the board closes the open NUT sessions so the clients reconnect at once.

## Home Assistant

1. Go to **Settings → Devices & Services**.
2. Press **Add Integration** and search for **Network UPS Tools (NUT)**.
3. Enter the address of the board and port `3493`.
4. Enter the NUT username and password, if you set them.
5. Confirm: Home Assistant finds the UPS and creates its sensors (battery, load, voltages, status…).

The commands of the UPS (battery test, beeper, shutdown, …) are available as Home Assistant actions only when the NUT credentials are set on the board and in the integration.

> [!TIP]
> Home Assistant identifies the UPS by its manufacturer, model and serial number. If you replace the UPS and want to keep the same device and its history, set `ups.mfr`, `ups.model` and `ups.serial` as [custom variables](web-interface.md#custom-variables).

## Linux: upsc, upscmd, upsrw

Install the NUT client tools (for example `sudo apt install nut-client`), then use `<ups name>@<address>`:

```bash
# All variables
upsc ups@192.168.1.50

# Commands supported by the UPS, then run one
upscmd -l ups@192.168.1.50
upscmd -u admin ups@192.168.1.50 test.battery.start.quick

# Writable variables, then change one
upsrw ups@192.168.1.50
upsrw -s battery.charge.low=20 -u admin ups@192.168.1.50
```

## Linux: upsmon (Automatic Shutdown of a Computer)

To shut a computer down when the battery runs low, add the board to `upsmon.conf` on that computer:

```
MONITOR ups@192.168.1.50 1 admin yourpassword secondary
```

The NUT username and password are those of the NUT Server page.

If no NUT client should handle the shutdown, the board can shut the UPS down by itself on low battery: see [Automatic shutdown](web-interface.md#automatic-shutdown). If the UPS raises low battery at the wrong time, see [ignorelb](web-interface.md#ignore-the-ups-low-battery-ignorelb).

## When the UPS Is Not Answering

When the UPS drops off the USB port for a moment and the same UPS comes back, the board keeps serving the last values meanwhile, as NUT does while its driver reconnects: for up to 5 seconds waiting for the UPS, and at most 30 seconds in all. The same happens across a power cycle of the USB port started by the board itself.

When the board has no fresh data from the UPS beyond that (UPS disconnected, a different UPS plugged in, USB link being recovered), NUT clients get `ERR DATA-STALE`, as with NUT. Home Assistant shows the sensors as *Unavailable* until the data come back.
