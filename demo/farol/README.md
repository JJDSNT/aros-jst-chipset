# Farol

*Farol* is Portuguese for lighthouse. A demonstration for `chipset.library`: one night at sea, told by a beam of light.

![Four moments of the first scene: sunset, the lamp lit, the beam turning, the beam towards us](../../docs/images/farol.png)

**The idea.** Every picture of an Amiga is drawn by a beam that sweeps the screen, line by line, and what the beam does
not reach does not exist. A lighthouse does the same with the sea. So the demo has one subject, light, and two machines share the
work: a modern processor computes *how much* light falls on each point, and the chipset decides *what colour* that light has, by changing 16 colours in the dark at the end of
each line. 256 lines, 4,096 changes in a picture, from a palette of 4,096.

No 68k code. The program uses the public interface of `chipset.library`, and everything seen and heard is computed when it starts or
while it runs: no pictures, samples or fonts from elsewhere.

**One clock.** Half a turn of the lamp and a bar of the tune both take 4.8 s. When a bar begins the beam points at us, and in that light one scene becomes the next.

It lasts 3 minutes and 12 seconds. The rest of this page tells what happens; it is better seen first.

<details><summary>The five scenes</summary>

| | Scene | What happens | Chipset | Native processor |
| --- | --- | --- | --- | --- |
| 1 | **Dusk** (0:00) | The sun goes down behind the water, the lamp is lit. There is a name in the haze, but only the beam shows it | 16 colours for each line, 4 bitplanes | Light in haze in 3D, reflections on waves |
| 2 | **Fog** (0:38) | The lamp is behind us now. Its beam finds a ship | The same | A ship of flat faces, turned, sorted and lit; two layers of fog |
| 3 | **Storm** (1:12) | On board. The lighthouse comes and goes behind the waves | Eight sprites as tall as the picture for the rain; lightning changes the palette | A sea in 3D, from near to far |
| 4 | **Signal** (1:50) | The ship speaks in Morse, with light and with sound. The stars, Orion among them, write down what it says | The voice is Paula's | 330 stars and their places |
| 5 | **Dawn** (2:29) | The night played backwards. The lamp is no longer needed, and neither is the beam that draws the picture | Copper colours, down to one line, a point, nothing | Clouds, gulls |

**Sound.** Paula's four channels: the sea, which becomes the wind; chords, computed as loops of two seconds in which each note
is there twice and almost in tune; a voice, which also says the Morse and runs through the storm; and a bell, which is the
drum and the thunder as well.

</details>

## Running it

`make farol` in this repository opens it in a window. In AROS: `Farol`, `Farol FROM 20` to begin later, Escape or the window's gadget to end. `Farol FROM 20 SHOT file` writes one picture as PPM.
A picture takes 7 of its 20 ms on the machine it was made on.
It is built with the library by `make library`, and `make check-aros` keeps a picture of several moments beside its logs.
