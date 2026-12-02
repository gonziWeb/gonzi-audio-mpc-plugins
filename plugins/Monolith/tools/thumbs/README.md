# Monolith miniatures: how to draw your own

Every model in the MODEL page has a miniature at the left of its button. Monolith draws them itself
(`tools/thumbs.py`), as generic silhouettes. You can replace any of them with hand-made art.

## The file

- One PNG per model, named after the model, spaces as `_`: `Ram_Muff.png`, `Fridge_SVT.png`, `4x12_Greenback.png`.
  The names are the ones on the MODEL page (the list is in `tools/thumbs.py`, `SPEC`).
- Put it in this folder (`plugins/Monolith/tools/thumbs/`), then run
  `python3 plugins/Monolith/tools/make_skin.py` and build (see the plugin's README).
- Square, any size; **520 x 520** is the size to draw at: since 1.8 the miniature is shown on the board at
  104 x 104 px (52 x 52 dots, so one dot = 10 x 10 px of the drawing) and on the MODEL page at 76 x 76 px (38 dots).
- Three tones only: dark (value 0-150) = lit dot; light grey (170-240) = faint unlit segment; white / transparent =
  nothing. Lines thinner than 10 px (one dot) vanish; 20 px to survive on the MODEL page too.
- Transparent background.

## How it should look

The screen is a Game & Watch LCD: one ink colour on a grey-green ground, no grey levels.

- **Dark = lit.** Draw the object as a dark silhouette (black or very dark); its light details (knobs, footswitch,
  speakers, grille lines, lamp) in white or a light colour, or simply left transparent inside the dark shape.
  Mid greys are turned into either dark or light: avoid them.
- **Big and simple.** At 38 x 38 dots a detail smaller than 1/40 of the square disappears. Think icon, not photo:
  the outline of the box, the number and place of the knobs, the footswitch, the speakers.
- **Fill the square** (a few dots of margin), centred. Wide things (racks, tape machines) are centred vertically.
- **Make it look like the original gear** the model is in the spirit of (the README's model tables say which):
  the enclosure's shape and proportions, the number and layout of the knobs, the footswitches, the iconic details.
  Someone who knows the pedal should recognise it at a glance.
- **But no logos, brand names, lettering or copies of a product's printed artwork.** The model names are evocative on purpose;
  a recognisable silhouette (a big three-knob box, a round fuzz, a wah rocker, a head on a 4x12) is enough.
- The shadow and the dot grid are added by make_skin: do not draw them.

## Examples

`examples.png` (in this folder) shows every miniature Monolith draws, as a guide to the size and level of detail.
Regenerate it with `python3 plugins/Monolith/tools/thumbs.py plugins/Monolith/tools/thumbs/examples.png`.
