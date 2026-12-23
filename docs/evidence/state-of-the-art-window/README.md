# State of the Art in an AROS window

2026-12-22, AROS `d02e9b6ff6`, hosted x86_64. `make watch` on a virtual 1280x1024
display, ended with the window's close gadget after about 40 seconds.

[sota-full.log](sota-full.log) has the number of frames received and presented, and the
seconds between the first frame and the end; [boot.log](boot.log) has the chipset's
totals. A run of 56 seconds before this one received 2,766 frames, 49.4 a second, and
presented all of them. A PAL Amiga completes about 50.

Screenshots, not included here because the demo is not ours to redistribute, showed
moving silhouettes of dancers, coloured interference patterns behind them and dark
transitions.

What this shows: the original JST and slave run the demo, and its picture reaches AROS
at the intended rate on this machine. Closing the window ended the program and AROS
shut down normally.

What it does not show: that every effect is correct, since there was no Amiga to
compare with; sound; keyboard input; the slave's own exit; or the demo from beginning
to end. The longest recorded run was about a minute.

The rate needs optimized code. With Rigel built without optimization, as the build
script did before, the same machine reached about 24 frames a second.
