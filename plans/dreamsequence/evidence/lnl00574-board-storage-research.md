# Board evidence for LNL00574 and external storage

This is an engineering lead, not a wiring instruction or evidence that an
upgrade can be installed on this particular instrument.

Roger Linn Design's [serial-number history](https://www.rogerlinndesign.com/where-to-buy/buying-used)
lists LNL00531 as the first 2016 LinnStrument and LNL00845 as the first 2017
unit. LNL00574 therefore falls in the listed 2016 range. It is after the
LNL00201 sensor-connector change and before the LNL00700 USB-jack change.
Those milestones do not establish the complete board revision or its routing.
The same manufacturer page warns that some components may have been replaced.

The [manufacturer's source-code page](https://www.rogerlinndesign.com/support/support-linnstrument-source-code)
describes both models as based on the Arduino Due circuit. Roger Linn
subsequently [clarified](https://www.kvraudio.com/forum/viewtopic.php?t=592069)
that the instrument does not contain an Arduino Due board, but uses the same
chip. Consequently the standard Due's published header layout cannot be
assumed to be present or accessible. The repository's description of an
Arduino Due inside the instrument should be understood as the compatible
processor/platform, not verified evidence of a removable Due module.

In this checkout, `linnstrument-firmware.ino` assigns SPI chip selects 10,
4 and 52 to LEDs, the sensor switches and the ADC, respectively. The SPI
transfers are used by `ls_leds.ino` and `ls_sensor.ino`, and their existing
initialization is part of the protected startup sequence. Sharing this bus
with storage would require a verified additional select, electrical isolation,
bounded bus ownership and measured sensor and LED behavior. Firmware pin
numbers alone do not prove that a signal reaches an accessible pad or is
otherwise unconnected in the physical board.

The manufacturer's [repair instructions](https://www.rogerlinndesign.com/support/support-ls-repair-old)
explicitly identify the LNL00700-and-later USB replacement procedure. They do
not establish equivalent access, solder pads, spare pins, regulator margin,
or clearance on LNL00574. No schematic, board photograph of the user's actual
unit, continuity test or physical examination was found in this research.
Neither the standard Due SPI header nor any selected external memory module
is therefore an approved installation route. A board-specific schematic or
qualified physical inspection and electrical measurements remain necessary.

A further search found the manufacturer's [sensor explanation](https://www.rogerlinndesign.com/support/how-linnstruments-sensor-works). Its schematic is explicitly a simplified 3-by-3 sensor circuit and the Arduino Due is shown in a prototype; neither establishes the production main-board pin routing or an accessible storage select. The manufacturer's [engineering downloads](https://www.rogerlinndesign.com/support/support-ls-engineering-files) describe mechanical panels, sides and chassis, not an identified production electrical schematic. These sources do not qualify a physical storage connection.
