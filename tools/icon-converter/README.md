# NeoClock Icon Converter

Standalone browser tool for converting PNG/GIF images to NeoClock `.nci` RGB565 icons.

Open `index.html` locally in a browser. It is intentionally separate from the ESP32 provisioning page.

The converter can also fetch a PNG/GIF URL directly. Paste the URL in the image URL field
and click **拉取 URL 并转换** to preview and download the converted NCI file (the source
server must allow browser CORS). This does not upload the icon to a device.
The LaMetric 8×8 animated GIF at
`https://developer.lametric.com/content/apps/icon_thumbs/18327` is prefilled as an example.
Set the icon name before downloading to choose the output filename.

## NCI upload examples

```bash
curl -X PUT http://<device-ip>/api/v1/icons/time \
  -H "Content-Type: application/octet-stream" \
  --data-binary @time.nci

curl -X PUT http://<device-ip>/api/v1/icons/date \
  -H "Content-Type: application/octet-stream" \
  --data-binary @date.nci
```

- `time.nci` overrides the icon on the Time page.
- `date.nci` overrides the icon on the Date page.

## API token (optional)

The device has no auth by default. To lock the API down:

```bash
# 1) set a token (8..32 chars) and enable auth in one call
curl -X PUT http://<device-ip>/api/v1/system \
  -H "Content-Type: application/json" \
  -d '{"apiToken":"my-secret-token","apiAuthEnabled":true}'

# 2) every later request must carry it
curl -H "X-Auth-Token: my-secret-token" http://<device-ip>/api/v1/version
```

The web tool has an **API Token** field next to the device address; fill it and every
request (including icon uploads) carries the header automatically.

Forgot the token? The factory-reset path (`ServerManager::erase()`) clears it together
with the WiFi credentials.

`GET /api/v1/capabilities` reports matrix size, icon limits, transition names and whether
auth is on, so clients don't have to hardcode any of it.
