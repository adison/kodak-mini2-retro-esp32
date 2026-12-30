# TODO

Recorded 2026-12-29. Firmware status (updated 2026-12-30):
- Done: the camera DQBUF timeouts stopped (the 2026-12-29 logs stream normally); the printer search
  and the print after the orientation fix were verified in Exp 021; the rainbow stripes are fixed by the
  inverted PCLK edge (Exp 022, 17.7% → 0.7% slipped frames).
- Open: the cause of the remaining 0.7% slips; why the SC101IOT 0x3640 delay register reads back 0
  (no datasheet); a pull request from `refactor-for-agent` to `main`.

## 1. Summarize the Bluetooth flow
- [x] (draft 2026-12-29: `docs/BT_FLOW_SUMMARY.md`, with a sequence diagram) One-page summary of the P210R Bluetooth flow: discovery → SDP → SPP connect →
      handshake (64/02/04) → print (05/07/08/09) → status (04 03 / 04 06) → disconnect.
- Source: `P210R_BLUETOOTH_GUIDE.md`, `PROTOCOL_NOTES.md`, `firmware/components/p210r_spp/`.
- Open question: is a sequence diagram needed?

## 2. Generalize into an agent project or skill
- [ ] Option A: a P210R skill (protocol, frame builder, image rules, safety rules).
- [ ] Option B: a reusable "reverse-engineer a BT device" agent project template
      (capture → extract → hypothesis → probe → evidence log), with P210R as the example.
- Open question: A, B, or both? Who uses it: only you, or public?

## 3. Post to Threads and LinkedIn
- [ ] Write the posts (ZH-TW and/or English?). The user posts them; nothing is posted automatically.
- Before posting, remove private data: the full printer BD_ADDR, the printer serial,
  the Mac/iPhone names, the email address. Check photos for the full address.
- Open question: is the repo going public, and under what license? Kodak/Prinics trademark wording?

## 4. Research: why could an agent do this?
- [ ] Main question: everything needed was available (APK, PacketLogger, ESP-IDF, docs).
      A human could do it too. Is the agent's edge focus, time, tirelessness, breadth of
      prior knowledge, or the speed of trying things out? Measure against this project
      (EVIDENCE_LOG timestamps, number of experiments, where the human was still needed:
      buttons, LEDs, sheets, judging the printed photo).
- [ ] 4a. How can a child learn from this? (e.g. hypothesis → experiment → evidence
      loop, reading logs, the "ask before using a sheet" safety habit)
- [ ] 4b. How should humans manage this? (what to approve, how to check evidence,
      roles: human = senses, hands, judgment; agent = search, code, bookkeeping)
- Search rule: exclude Simplified Chinese sources. Label claims [INFERRED]/[UNVERIFIED].

## 5. ESP32 camera image quality vs. print quality
- [ ] The ESP32 camera image looks poor. Does that matter on the printed photo?
- Known facts: the SC101IOT gives 1280×720. After the 90° turn, the 640×1024 print area
  is cut from it 1:1, with no upscaling. The printer takes exactly 640×1024, and the iOS
  app also shrinks phone photos to 640×1024. JPEG quality 85, 4:4:4.
- [INFERRED] Resolution is limited by the printer, not the camera. Noise, color, white
  balance, exposure and dynamic range come from the sensor and the ISP settings, and
  may still show on paper.
- Test idea (uses sheets, ask first): print the same scene from the iPhone app and from
  the ESP32. Compare sharpness, noise, color and dark areas.
- Cheaper first steps (no sheets): compare the dumped job JPEG with an iPhone job
  JPEG at 640×1024 on screen; try ISP settings (AWB, AE, sharpening); try JPEG
  quality 85 vs. 95.

## 6. Turn the work log into an article, and keep a more detailed log
- [x] (draft 2026-12-29: `docs/ARTICLE_zh-TW.md`) 6a. Write an article from the work log: the story of the project, the dead ends,
      and how each step was proven. This is the base for the Threads/LinkedIn posts (#3)
      and the research (#4).
- [x] (2026-12-29: `WORKLOG.md`, written from the transcript; add entries as you go) 6b. A more detailed work log for later reverse-engineering projects. Today
      `EVIDENCE_LOG.md` + `EVIDENCE_LOG_part1.md` (about 500 lines) keep the results, but
      not the path: wrong guesses, why a guess was dropped, what the human did (buttons,
      LEDs, sheets), how long each step took.
- Sources:
  - The full session transcript (28 MB, one session). It has every command, output and
    user message. Backed up on 2026-12-29 to
    `captures/chatlog/session-67d2ad37-20261229T014223Z.jsonl` (git-ignored; sha256
    e944eb61…), plus subagent logs and tool outputs in the matching `-extra/` folder.
  - The git history (7 commits) and the `captures/` timestamps.
- Proposal: a `WORKLOG.md` with one entry per step: time (UTC), goal, hypothesis,
  action, result, decision, who did it (agent/human). Write it from the transcript once,
  then add an entry as each step happens.
- Open questions: article language (ZH-TW/English) and length; should the work log stay
  private (it has the full address, device names and the email) or be cleaned for the repo?

## 7. `enhance` branch: more ways to trigger SHOOT
- [ ] Create an `enhance` branch from main. Add triggers that take a photo:
  - voice (a spoken word, e.g. "cheese");
  - gesture (e.g. a wave or a thumbs-up, from the camera or a gesture sensor);
  - presence (PIR / mmWave human-presence sensor as an on/off switch).
- Requirement: a trigger works only when its hardware is there. Without the input
  hardware, nothing changes (same screens, same boot, no errors on screen).
- Design idea:
  - Detect each device at boot (I2C address probe, BSP module detect, or a Kconfig
    switch for parts that cannot be detected). Log which triggers are active.
  - Each trigger only calls the same "shoot" path the AI key uses, so print
    confirmation stays required (a trigger can never print by itself).
  - Keep detection code in its own module with host tests (the trigger logic,
    debounce/cool-down) like `tap_filter`.
- Hardware chosen (2026-12-29): **ESP-Mosaico Interaction module** (V1.1). From the vendor
  sheet: 6 addressable RGB LEDs (WS2812), 2 buttons (left/right) with touch & key pads,
  PIR motion sensor (120°, 6 m), ambient light sensor (LDR), 940 nm IR emitter (40°).
  - BSP support: `components/mosaico_module_interact` in the pinned BSP. It finds the
    module through `mosaico_module_mgr` (module EEPROM descriptor, presence debounce).
    So "only when the module is plugged in" comes for free [INFERRED, read from the
    README and header; not run yet].
  - Mapping idea: PIR → presence trigger (shoot after a short countdown on the LEDs);
    left/right buttons → RETAKE / SHOOT; LEDs → countdown and status (connecting,
    printing pass); ambient light → "too dark" hint.
  - Not on this module: a microphone (voice) and a gesture sensor. Voice needs another
    mic.
- Gesture trigger (user spec, 2026-12-29): from the **camera image**, detect the hand
  sign "七" (seven): thumb and index finger open in an L shape.
  - Plan A: a hand / hand-pose model (ESP-DL style). Whether ESP-DL models run on the
    ESP32-S31 is not known yet [UNVERIFIED].
  - Plan B, if no model can be loaded: find a **yellow L** in the image. Color threshold
    on the UYVY frame we already have (yellow = high Y, low U), on a small sub-sampled
    image every few frames; keep the largest yellow blob and check its shape is an L
    (two arms at a right angle). Pure C, host-tested like `uyvy_check`.
  - Both plans: N frames in a row before it counts, then a cool-down; it only starts
    SHOOT (with a countdown), never a print.
  - User answers (2026-12-29):
    - The "yellow L" is the bare hand (skin) making the "七" sign; no marker.
    - Mirrored L counts; an L lying on its side counts too (any of the 8 flips/turns).
    - Distance: on hold. Instead of distance, use the hand's size in the image (blob area
      as a share of the frame) as the limit. If real distance is needed later: shoot an
      object of known width W at a known distance D, measure its width w in pixels, then
      focal length in pixels f = w·D/W, and distance = f·W/w.
  - Risks for plan B (skin color):
    - Skin color shifts a lot with light and white balance. Use a wide skin range (in
      YUV) that covers all skin tones, not one; tune it on recorded frames.
    - The face and arms are skin too. The largest skin blob is often the face, so do
      not just take the largest blob; check every blob for an L shape and drop round,
      compact ones.
  - Shape test idea: an L fills 3 of the 4 quadrants of its bounding box and leaves one
    empty. That holds for all 8 flips/turns. Tilted hands (not at 90°) need the blob's
    main axis first (image moments) [INFERRED].
  - Hardware check (2026-12-29, BSP example `interaction_board_demo` + startup LED blink,
    USB log and an I2C scan): camera found on the left slot (EEPROM 0x50, type 0x07),
    Interaction module on the **right** slot (EEPROM 0x51, type 0x16, touch buttons,
    6 LEDs). User check: LED blink, buttons and PIR work. Light sensor not reported yet.
    - The camera supports the left slot only (BSP README); the Interaction module works
      on either slot. Both modules were found at the same time; the camera was not
      streaming during this test.
    - First try found nothing on the right slot; after a power-off and re-seat it was
      found [INFERRED: not seated, or plugged in while powered]. Power off before
      changing modules.
- Open questions: voice and gesture hardware; countdown length; cool-down between shots;
  should PIR shoot only once per person passing?

## 8. Finish the Apple-host tests (Exp 020)
- Done: A (the printer speaks iAP2 to the Mac on its iAP2 record) and B (an Apple OUI
  alone makes the printer silent to the ESP32). See `EVIDENCE_LOG.md`.
- [ ] A2 again with a Mac HCI capture: did the Mac's iAP2 detect reach the air?
- [ ] C: ESP32 with a laptop Class of Device (factory OUI).
- [ ] D: ESP32 with an Apple Device ID (PnP) SDP record (factory OUI).
- [ ] E: ESP32 opens the printer's iAP2 record. Does it get detect too?
- [ ] Is it one Apple OUI or a list? Try a second Apple OUI.
- All listen-only, no sheet. Each needs a probe flash (download mode); the camera app
  must be flashed back afterwards.

## 9. From a hardware-bound project to one any agent can port
- Question (user, 2026-12-29): this project is bound to one board (ESP32-S31 Mosaico).
  How do we turn it into one that most agents can use to connect *their own* hardware
  to the P210R? Restructure this repo, open an `agent` branch for it, or start a new
  project? Related to #2 (skill / agent project).
- Suggestion (to discuss; nothing decided):
  - **Same repo, directories instead of a branch.** A long-lived branch drifts away from
    `main` and every protocol fix has to be made twice. Ports belong side by side on `main`.
  - Split by what does not depend on hardware:
    1. `spec/`: the protocol as data (frame table, state machine, image rules) plus test
       vectors cut from the captures (hello, info, job header, pull/data, status). This
       is the part every port needs.
    2. `core/`: portable C (and Python) for framing, handshake and the job state machine,
       with only callbacks for "send bytes", "bytes received", "time". `p210r_spp` is
       close: `jpeg_normalize.c` has no ESP-IDF calls, `print_job.c` only uses a FreeRTOS
       stream buffer; `spp_tx.c` and `probe_log.c` are the ESP-IDF glue (2026-12-29 check).
    3. `ports/esp32s31-mosaico/` (today's firmware), later `ports/linux-bluez/` and
       others. A port only does SPP/SDP, the clock, and where the JPEG comes from.
    4. `AGENTS.md` (or a skill, see #2): what hardware a port needs (Bluetooth Classic
       SPP with SDP, no Apple OUI, RAM for a ~200-300 KB JPEG [INFERRED]), the
       steps to bring up a port, and a conformance test: replay the vectors, then a
       listen-only check against the real printer, then one approved print.
  - **A new repo later**, only when a second port exists and the spec/core is stable:
    move `spec/` + `core/` to a library repo and keep this one as the ESP32 example.
  - Hosts that cannot do it: macOS/iOS over plain SPP (Apple OUI, Exp 020). Linux with
    BlueZ, Windows, Android and Bluetooth Classic microcontrollers should work [UNVERIFIED].
