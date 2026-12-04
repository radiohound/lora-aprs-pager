# PicoTTS (SVOX Pico), Apache License 2.0

The text-to-speech engine and its American English voice (lang/en_ta.bin, lang/en_sg.bin = en-US_ta.bin, en-US_lh0_sg.bin), from
https://github.com/DiUS/esp-picotts (commit 4ff0437), Copyright (C) 2008-2009 SVOX AG, ESP32 resource loading Copyright (C) 2024 DiUS
Computing Pty Ltd. The licence text is in NOTICE.

Changes made here: picorsrc.c renamed to picorsrc_core.inc and compiled as part of esp_picorsrc.c; the data length read in
esp_picorsrc.c fixed (it combined the bytes with logical instead of bitwise OR); picoos_quick_exp in picoos.c replaced by the portable
version from the DiUS wrapper; the DiUS task wrapper and the picorsrc.c file list entry are not used (see src/app/tts.cpp).
