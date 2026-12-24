# Farol

*Farol* is Portuguese for lighthouse. A demonstration for `chipset.library`: one night at sea, told by a beam of light.

![Four moments of the first scene: sunset, the lamp lit, the beam turning, the beam towards us](../../docs/images/farol.png)

**The idea.** Every picture of an Amiga is drawn by a beam that sweeps the screen, line by line, and what the beam does
not reach does not exist. A lighthouse does the same with the sea. So the demo has one subject, light, and two machines share the
work: a modern processor computes *how much* light falls on each point, and the chipset decides *what colour* that light has, by changing 16 colours in the dark at the end of
each line. 256 lines, 4,096 changes in a picture, from a palette of 4,096.

No 68k code. The program uses the public interface of `chipset.library`, and everything seen and heard is computed when it starts or
while it runs: no pictures, samples or fonts from elsewhere.

| | Scene | What happens | Chipset | Native processor | State |
| --- | --- | --- | --- | --- | --- |
| 1 | **Dusk** (0:00) | The sun goes down behind the water. The lamp is lit, and its beam begins to turn | Copper colours in each line, 4 bitplanes, 4 voices | Light in haze in 3D, reflections on waves, dither | First version |
| 2 | **Fog** (0:40) | The beam finds a ship, a shape of flat faces, seen only while it is lit | Second playfield, scrolling in each line | Geometry, hidden surfaces | To do |
| 3 | **Storm** (1:15) | Waves as high as the tower; lightning turns the palette over; rain | Blitter for the rain, sprites for the spray, HAM for lightning | A sea in 3D, ray by ray | To do |
| 4 | **Signal** (1:55) | The ship answers in light, the bell falls silent, the words appear in Morse and then in letters | Sprites, volume and period modulated by Paula | Timing from the tune | To do |
| 5 | **Dawn** (2:30) | The night played backwards. The lamp goes out, and the picture with it: the beam has stopped | Copper alone, down to one colour | Nothing | To do |

**Sound.** A sea of noise that breathes, a bass and a high voice that change with each bar of 4.8 s, and a bell whose partials are
not in tune, as on a buoy. Later scenes add to it.

## Running it

`Farol`, `Farol FROM 20` to begin later, Escape or the window's gadget to end. `Farol FROM 20 SHOT file` writes one picture as PPM.
It is built with the library by `make library`, and `make check-aros` keeps a picture of several moments beside its logs.
