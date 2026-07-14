# Wiring

Read this before connecting anything — the servo's power draw can brown out the ESP32's WiFi if grounding isn't handled correctly, and grasp/release motion should never surprise you while wiring.

## GPIO pin

Default signal pin: **GPIO 18** (`SERVO_PIN` in `firmware/esp32_servo_node/include/config.h`). It's LEDC-PWM capable and avoids the pins that commonly cause ESP32 boot/wiring problems:

| Avoid | Why |
|---|---|
| GPIO 0, 2, 5, 12, 15 | Strapping pins — wrong boot-time level can put the board into flash/download mode or brick the boot |
| GPIO 34–39 | Input-only, cannot drive PWM output |
| GPIO 1, 3 | UART0 (used for USB serial / flashing / `Serial.print` logs) |

If you need a different pin (board layout, obstruction, etc.), change `SERVO_PIN` and stay within the LEDC-capable output pins for your specific WROOM-32 module.

## Power and ground — read this before connecting

Your servo, step-down converter, and ESP32 are three separate items joined by independent dupont wires (not next to each other), which makes it easy to forget one connection. Wire it as:

1. **Servo power (V+)** comes from the step-down converter's output — sized for the servo's stall current (a small hobby servo can spike to 1–2A when stalled), not from the ESP32's 5V or 3.3V pin. The ESP32's onboard regulator is not sized for servo current draw.
2. **Common ground is mandatory**: the step-down converter's output ground, the servo's ground, and the ESP32's `GND` must all be tied together, even though power is being routed independently. Without a shared ground reference, the PWM signal has no valid logic-level reference at the servo and behavior will be erratic or nonexistent. This is the single most common wiring mistake in this kind of setup — double check it.
3. **Signal** — `SERVO_PIN` (GPIO 18) → the servo's signal wire. The ESP32 outputs 3.3V logic; most hobby PWM servos accept a 3.3V high signal fine, but it's out of spec on paper (many servos are rated against a 5V logic input). If the servo behaves erratically only under WiFi/PWM load, a level shifter (3.3V → 5V) on the signal line is the first thing to try.
4. **Decoupling capacitor**: put a 470–1000µF capacitor across the servo's power rail (V+ to GND), physically close to the servo. Servos draw current in sharp spikes when moving/stalling, and those spikes can sag the rail enough to brown out the ESP32's WiFi radio — a very common intermittent-disconnect symptom in exactly this kind of setup.

## Boot behavior

The firmware does not move the servo or attach the PWM output at boot — see "Boot safety" in `docs/architecture.md`. It's safe to power the whole system up with the gripper in any position; nothing moves until the first command arrives from the bridge (which itself only sends a command in response to a GUI button press or slider move).

## Flashing (once the ESP32 is connected via USB)

- PlatformIO Core is available at `~/.platformio/penv/bin/pio` (bundled by the VS Code PlatformIO extension).
- Your user account is already in the `dialout` group, so `/dev/ttyUSB0` (or similar) should be accessible without extra `udev`/`usermod` steps — if PlatformIO can't open the port, check `ls -l /dev/ttyUSB*` and confirm the group.
- Copy `firmware/esp32_servo_node/include/wifi_credentials.h.example` to `wifi_credentials.h` (gitignored) and fill in your WiFi credentials before flashing.
- From `firmware/esp32_servo_node`: `~/.platformio/penv/bin/pio run --target upload`.
