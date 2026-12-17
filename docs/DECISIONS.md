# Design decisions

Review these entries when an earlier note and a newer prototype point in different directions. The source defines current behaviour. A preference here does not imply a feature has shipped.

| ID | Status | Decision and reason | Revisit when |
| --- | --- | --- | --- |
| D01 | Direction | Keep seven recognisable instruments. Share DSP components where the behaviour matches. A bass tie and a drum restrike require different state handling. | A second working voice exposes a better common boundary. |
| D02 | Preferred prototype | Start with bars. The musician found them easier to read than segments or the hybrid view. Keep pitch guides. | Compare writing the same phrase in JUCE. |
| D03 | Preferred prototype | Test Tune, Vel and Length on a shared grid. One vertical gesture frees horizontal motion for drawing. | Trackpad tests show frequent mode errors. |
| D04 | Open | Keep the pitch viewport still during editing. No final octave span or scale lock has been chosen. | Compare narrow and wide phrases without losing the reference line. |
| D05 | Direction | Plan the interface as a whole and validate in small working slices. Earlier advice to wait for a fixed number of basslines is historical. | A new gesture affects several voices. |
| D06 | Proposed | Separate entry resolution from pattern duration. Existing hits stay at their musical positions when resolution changes. | The fill test and project round trip pass. |
| D07 | Proposed | Keep extreme resonance playable while eliminating unintended numerical growth. Prioritise the Perc filter before new resonator models. | Native tests and matched listening are available. |

For a new entry, give the musical problem, status, chosen behaviour, rejected alternative, evidence and a reason to reopen it. Link the relevant commit or listening test. Keep superseded entries traceable.
