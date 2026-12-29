# TODO

Recorded 2026-12-29. Firmware work (camera DQBUF timeouts, printer-search hardware test)
is tracked in the agent memory note `camera-printer-status`, not here.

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
